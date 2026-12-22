#define _POSIX_C_SOURCE 200809L
#include "compiler/portable.h"
#include "bytecode/image.h"
#include "core/storage.h"
#include "diagnostics/error.h"
#include "runtime/class.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef uint32_t Id;
#define ABSENT UINT32_MAX
#define NONE (ABSENT-1)
enum { LIMIT = 4096, MAX_FILE = 16 << 20 };
typedef struct { Buffer bytes; Id size, count; } Section;
static Section pool, types, globals, functions, classes, code, handlers, debug, locations, symbols;
static Section *sections[] = {&pool,&types,&globals,&functions,&classes,&code,&handlers,&debug};
static int stripped;
static const char *source_text;

static void append(Section *s, const void *data, size_t n) {
    if (!n) return;
    if (n > MAX_FILE - s->size) fail(-1, "bytecode image too large");
    unsigned char *p = reserve(&s->bytes, s->size+n, 1, -1);
    memcpy(p+s->size, data, n);
    s->size += n;
}

static void number(Section *s, uint64_t x, unsigned n) {
    unsigned char bytes[8];
    for (unsigned i = 0; i < n; i++) bytes[i] = (unsigned char)(x >> (8*i));
    append(s, bytes, n);
}

static void word(Section *s, Id x) { number(s, x, 4); }

static void patch(Section *s, Id at, Id x) {
    unsigned char *p = s->bytes.data;
    for (unsigned i = 0; i < 4; i++) p[at+i] = (unsigned char)(x >> (8*i));
}

static Id text(const char *name) {
    size_t len = strlen(name);
    number(&pool, 15, 1);
    word(&pool, len);
    append(&pool, name, len);
    return pool.count++;
}

static Id literal(Token *t) {
    if (t->kind == STRING) return text(t->text);
    if (t->kind == NAME) {
        number(&pool, 1, 1);
        number(&pool, !strcmp(t->text, "true"), 1);
    } else {
        Value v = numeric_literal(t->text, t->offset);
        uint64_t bits;
        if (v.type == REAL) memcpy(&bits, &v.real, sizeof bits);
        else bits = v.type == U64 ? v.wide : (uint64_t)v.number;
        number(&pool, v.type == REAL ? 11 : v.type == U64 ? 9 : 5, 1);
        number(&pool, bits, 8);
    }
    return pool.count++;
}

static Class *owners[256];
static Id class_id(Class *owner) {
    for (Id i = 0; i < classes.count; i++) if (owners[i] == owner) return i;
    fail(-1, "unresolved class");
}

static Id descriptor(const char *name) {
    static const Id tags[] = {[INT]=5,[BOOL]=1,[STR]=15,[LIST]=16,[I8]=2,[I16]=3,[I32]=4,
        [U8]=6,[U16]=7,[U32]=8,[U64]=9,[REAL]=11,[F32]=10,[UF32]=12,[UF64]=13,[CHAR]=14,[DICT]=17};
    static const char *named[LIMIT];
    if (!name) return 0;
    if (!strcmp(name, "none")) return NONE;
    if (!strcmp(name, "Error")) return 18;
    Type t = type_name(name);
    if (t) return tags[t];
    Class *owner = find_class(name);
    if (!owner && !error_name(name)) fail(-1, "unknown type '%s'", name);
    for (Id i = 0; i < types.count; i++) if (!strcmp(name, named[i])) return 256+i;
    if (types.count == LIMIT) fail(-1, "too many named types");
    named[types.count] = name;
    word(&types, text(name));
    number(&types, owner ? 1 : 2, 1);
    word(&types, owner ? class_id(owner) : ABSENT);
    return 256 + types.count++;
}

static Id annotation(Token *t) { return t ? descriptor(t->text) : 0; }

typedef struct { Id type, flags, name, start; } Local;
static struct {
    Id id, start, arity, receiver, top, peak, last_location;
    bool constructor;
    Local locals[LIMIT];
} fn;
static Id pc(void) { return code.size - fn.start; }
static Id slot(Node *n) {
    Id id = n->slot;
    return id + (fn.receiver != ABSENT && id >= fn.arity);
}

static Id temps(Id count) {
    if (count > LIMIT - fn.top) fail(-1, "portable frame exceeds 4096 slots");
    Id base = fn.top;
    fn.top += count;
    if (fn.peak < fn.top) fn.peak = fn.top;
    return base;
}

static void line(Token *t) {
    if (stripped || fn.last_location == pc()) return;
    fn.last_location = pc();
    int col = 1;
    while (col <= t->offset && source_text[t->offset-col] != '\n') col++;
    word(&locations, fn.id);
    word(&locations, pc());
    word(&locations, 0);
    word(&locations, t->line);
    word(&locations, col);
    locations.count++;
}

static void op(Id opcode, Id modes) { number(&code, opcode | (modes << 8), 2); }
static void arg(Id x) { word(&code, x); }
static void move(Id d, Id src, Id mode) { op(0x11, mode << 2); arg(d); arg(src); }
static void branch(Id target) { op(0x40, 0); arg(target); }
static Id jump(Id opcode, Id cond) {
    op(opcode, 0);
    if (opcode != 0x40) arg(cond);
    arg(0);
    return code.size-4;
}

static void declare(Node *n) {
    Id t = n->form == CATCH ? 0 : annotation(n->type);
    Id i = slot(n);
    fn.locals[i] = (Local){t, n->immutable, stripped ? 0 : text(n->token->text)+1, pc()};
    if (n->shared) {
        n->entry = globals.count++;
        word(&globals, text(n->token->text));
        word(&globals, t);
        word(&globals, n->immutable);
    }
}

static void reset(Id id) { op(0x10, 0); arg(id); }
static void expression(Node *n, Id d);
static Id evaluate(Node *n) {
    Id d = temps(1);
    expression(n, d);
    return d;
}

static Id arguments(Node *args, Id *count) {
    *count = 0;
    for (Node *a = args; a; a = a->next) (*count)++;
    if (!*count) return 0;
    Id base = temps(*count), i = base;
    for (Node *a = args; a; a = a->next) expression(a, i++);
    return base;
}

static void window(Id base, Id count) { arg(base); number(&code, count, 2); }

/* Shared bindings have one authoritative GLOBAL entry. Only entry code
   may address that cell directly as a mutating operand. */
static bool shared(Node *n) {
    return !n->global && n->binding && n->binding->shared;
}

static Id operand(Node *n) {
    return shared(n) ? (Id)n->binding->entry : slot(n);
}

static Id receiver(Node *n) {
    if (n->form == THIS) return fn.receiver;
    if (n->form == READ && !n->global) return operand(n);
    return evaluate(n);
}

static bool string_expr(Node *n) {
    if (n->form == LITERAL) return n->token->kind == STRING;
    if (n->form == CAST) return !strcmp(n->token->text, "string");
    if (n->form == BINARY && n->token->kind == '+') return string_expr(n->left);
    if (n->form == READ && n->binding) {
        if (n->binding->type) return !strcmp(n->binding->type->text, "string");
        if (n->binding->form == ASSIGN && n->binding->left && n->binding->left->form == LITERAL)
            return n->binding->left->token->kind == STRING;
    }
    return false;
}

static Id binary(Node *n) {
    switch (n->token->kind) {
    case '+': return string_expr(n->left) || string_expr(n->right) ? 0xa2 : 0x20;
    case '-': return 0x21;
    case '*': return 0x22;
    case '/': return 0x23;
    case '%': return 0x24;
    case EQ: return 0x30;
    case NE: return 0x31;
    case '<': return 0x32;
    case LE: return 0x33;
    case '>': return 0x34;
    case GE: return 0x35;
    default: fail(n->token->offset, "unsupported binary operator");
    }
}

/* Each expression owns its temporaries until its destination is complete.
   Argument windows are reserved before lowering any nested calls. */
static void expression(Node *n, Id d) {
    Id saved = fn.top, x, y, base, count;
    Token *t = n->token;
    switch (n->form) {
    case LITERAL: move(d, literal(t), 2); break;
    case READ:
        if (n->binding && n->binding->shared) move(d, n->binding->entry, 1);
        else move(d, slot(n), 0);
        break;
    case THIS: move(d, fn.receiver, 0); break;
    case CLASS_NAME: op(0x60, 0); arg(d); arg(class_id(n->klass)); break;
    case MAKE_ERROR: case MEMBER:
        x = evaluate(n->left);
        if (n->form == MEMBER) { op(0x62, 0); arg(d); arg(x); arg(text(t->text)); }
        else { op(0x90, 0); arg(d); arg(descriptor(t->text)); arg(x); }
        break;
    case ARRAY: case MAP:
        base = arguments(n->args, &count);
        op(n->form == ARRAY ? 0x70 : 0x71, 0);
        arg(d); window(base, count);
        break;
    case METHOD: case SUPER_INIT: case CONSTRUCT: case CALL:
        x = 0;
        if (n->form == METHOD && n->left->form != SUPER) x = receiver(n->left);
        if (n->form == CONSTRUCT) {
            x = temps(1);
            if (n->klass) { op(0x60, 0); arg(x); arg(class_id(n->klass)); }
            else move(x, slot(n), 0);
        }
        base = arguments(n->args, &count);
        if (n->form == CALL) {
            op(0x50, 0); arg(n->discard ? ABSENT : d); arg(n->function->entry);
        } else if (n->form == METHOD) {
            bool super = n->left->form == SUPER;
            op(super ? 0x65 : 0x51, shared(n->left) ? 4 : 0); arg(n->discard ? ABSENT : d);
            arg(super ? class_id(n->left->klass) : x); arg(text(t->text));
        } else if (n->form == SUPER_INIT) { op(0x64, 0); arg(class_id(n->klass)); }
        else { op(0x61, 0); arg(d); arg(x); }
        window(base, count);
        if ((n->form == CALL || n->form == METHOD) && !n->discard && !n->retain_ref)
            move(d, d, 0);
        break;
    case CAST:
        x = evaluate(n->left);
        y = descriptor(t->text);
        if (y > 15) fail(t->offset, "cast requires scalar target");
        op(0xa0, 0); arg(d); arg(y); arg(x);
        break;
    case UNARY: case LENGTH:
        x = evaluate(n->left);
        op(n->form == LENGTH ? 0x75 : t->kind == '-' ? 0x25 : t->kind == '+' ? 0x26 : 0x36, 0);
        arg(d); arg(x);
        break;
    case INDEX: case BINARY:
        x = evaluate(n->left);
        y = evaluate(n->right);
        if (n->form == BINARY && binary(n) == 0xa2) {
            if (n->left->form == READ && n->left->binding->form == CATCH) {
                op(0xa1, 0); arg(x); arg(x);
            }
            if (n->right->form == READ && n->right->binding->form == CATCH) {
                op(0xa1, 0); arg(y); arg(y);
            }
        }
        op(n->form == INDEX ? 0x72 : binary(n), 0); arg(d); arg(x); arg(y);
        break;
    case CONDITIONAL:
        x = jump(0x42, evaluate(n->left));
        expression(n->right, d);
        y = jump(0x40, 0);
        patch(&code, x, pc());
        expression(n->otherwise, d);
        patch(&code, y, pc());
        break;
    case AND: case OR:
        expression(n->left, d);
        x = jump(n->form == AND ? 0x42 : 0x41, d);
        expression(n->right, d);
        op(0x36, 0); arg(d); arg(d);
        op(0x36, 0); arg(d); arg(d);
        patch(&code, x, pc());
        break;
    default: fail(t->offset, "unsupported portable expression");
    }
    fn.top = saved;
}

typedef struct { Id breaks, continues; } Loop;
static void link_jump(Id *head) {
    branch(*head);
    *head = code.size-4;
}

static void resolve_jumps(Id at) {
    while (at) {
        unsigned char *p = (unsigned char *)code.bytes.data + at;
        Id next = p[0] | (Id)p[1]<<8 | (Id)p[2]<<16 | (Id)p[3]<<24;
        patch(&code, at, pc());
        at = next;
    }
}

static void sync_global(Node *n) {
    if (n->binding && n->binding->shared) {
        op(0x12, 0); arg(n->binding->entry); arg(slot(n));
    }
}

static void assignment(Node *n, Id src) {
    if (n->global) {
        op(0x12, 0); arg(n->binding->entry); arg(src);
        return;
    }
    if (n->declaration) { declare(n); reset(slot(n)); }
    move(slot(n), src, 0);
    sync_global(n);
}

static void statements(Node *root, Loop *outer);

static void repeat(Node *n) {
    Loop loop = {0};
    Id begin = pc(), cond, index = 0, limit = 0;
    if (n->form == WHILE) cond = evaluate(n->left);
    else {
        declare(n);
        reset(slot(n));
        if (n->form == LOOP) {
            index = evaluate(n->left);
            limit = evaluate(n->right);
        } else {
            Id items = slot(n) + 1;
            expression(n->left, items);
            Node *collection = n->left;
            if (collection->form == READ && collection->binding) collection = collection->binding;
            if (collection->form == MAP || (collection->type && !strcmp(collection->type->text, "dict")) ||
                (collection->form == ASSIGN && collection->left && collection->left->form == MAP)) {
                op(0x76, 0); arg(items); arg(items);
            }
            index = temps(1);
            move(index, 0, 3);
            limit = temps(1);
            op(0x75, 0); arg(limit); arg(items);
        }
        begin = pc();
        cond = temps(1);
        op(0x32, 0); arg(cond); arg(index); arg(limit);
    }
    Id end = jump(0x42, cond);
    if (n->form == LOOP) move(slot(n), index, 0);
    if (n->form == EACH) {
        op(0x72, 0); arg(slot(n)); arg(slot(n)+1); arg(index);
    }
    statements(n->body, &loop);
    resolve_jumps(loop.continues);
    if (n->form != WHILE) {
        op(0x20, 48); arg(index); arg(index); arg(1);
    }
    branch(begin);
    patch(&code, end, pc());
    resolve_jumps(loop.breaks);
}

static void guarded(Node *n, Loop *loop) {
    Id start = pc(), exits = 0;
    op(0, 0);
    statements(n->body, loop);
    Id end = pc();
    link_jump(&exits);
    for (Node *h = n->otherwise; h; h = h->next) {
        declare(h);
        word(&handlers, fn.id); word(&handlers, start); word(&handlers, end);
        word(&handlers, pc()); word(&handlers, h->type ? annotation(h->type) : 18);
        word(&handlers, slot(h));
        handlers.count++;
        statements(h->body, loop);
        link_jump(&exits);
    }
    resolve_jumps(exits);
}

/* GET yields an independent copy. For a nested assignment, write each
   modified child back to its parent, from the leaf to the root. */
static void set_member(Node *base, Id object, Node *assignment) {
    if (base == assignment->left) {
        Id value = evaluate(assignment->right);
        op(0x63, shared(base)); arg(object); arg(text(assignment->token->text)); arg(value);
        return;
    }
    Node *member = assignment->left;
    while (member->left != base) member = member->left;
    Id child = temps(1), key = text(member->token->text);
    op(0x62, shared(base) ? 4 : 0); arg(child); arg(object); arg(key);
    set_member(member, child, assignment);
    op(0x63, shared(base)); arg(object); arg(key); arg(child);
}

static void statements(Node *root, Loop *outer) {
    for (Node *n = root; n; n = n->next) {
        if (n->form == FUNCTION || n->form == CLASS) continue;
        line(n->token);
        Id saved = fn.top, x, y;
        switch (n->form) {
        case IF: {
            Id exits = 0;
            Node *arm = n;
            do {
                x = jump(0x42, evaluate(arm->left));
                fn.top = saved;
                statements(arm->body, outer);
                link_jump(&exits);
                patch(&code, x, pc());
                arm = arm->otherwise;
            } while (arm && arm->form == IF && !arm->next);
            statements(arm, outer);
            resolve_jumps(exits);
            break;
        }
        case LOOP: case EACH: case WHILE: repeat(n); break;
        case BREAK: case CONTINUE:
            if (!outer) fail(n->token->offset, "outside loop");
            link_jump(n->form == BREAK ? &outer->breaks : &outer->continues);
            break;
        case TRY: guarded(n, outer); break;
        case THROW: case PANIC:
            x = evaluate(n->left);
            op(n->form == THROW ? 0x91 : 0x92, 0); arg(x);
            break;
        case PRINT:
            x = arguments(n->args, &y);
            op(0xc0, 0); number(&code, 0, 2); window(x, y);
            break;
        case RETURN:
            if (fn.constructor) {
                if (n->left) evaluate(n->left);
                op(1, 0);
            } else if (!n->left) op(1, 0);
            else if (n->left->form == ADDRESS_OF) { op(3, 0); arg(slot(n->left)); }
            else { x = evaluate(n->left); op(2, 0); arg(x); }
            break;
        case METHOD: case CONSTRUCT: case CALL: case SUPER_INIT:
            evaluate(n);
            break;
        case FIELD_SET: {
            Node *base = n->left;
            while (base->form == MEMBER) base = base->left;
            set_member(base, receiver(base), n);
            break;
        }
        case UPDATE: case APPEND:
            x = evaluate(n->left);
            y = n->right ? evaluate(n->right) : 0;
            op(n->right ? 0x73 : 0x74, shared(n)); arg(operand(n)); arg(x);
            if (n->right) arg(y);
            break;
        case WRITE:
            x = evaluate(n->left);
            op(0x81, 0); arg(slot(n)); arg(x);
            break;
        case REF:
            if (n->declaration) declare(n);
            reset(slot(n));
            op(0x80, shared(n->left) ? 4 : 0); arg(slot(n)); arg(operand(n->left));
            sync_global(n);
            break;
        case ASSIGN:
            if (!n->global && !n->body && (n->left->form == CALL || n->left->form == METHOD)) {
                if (n->declaration) { declare(n); reset(slot(n)); }
                n->left->retain_ref = 1;
                expression(n->left, slot(n));
                sync_global(n);
            } else {
                x = evaluate(n->left);
                if (n->body) {
                    y = evaluate(n->body->left);
                    assignment(n->body, y);
                }
                assignment(n, x);
            }
            break;
        default: fail(n->token->offset, "unsupported portable statement");
        }
        fn.top = saved;
    }
}

static void function(Node *n, Node *root, int slots, Node *main_fn) {
    bool defaults = n && n->form == CLASS;
    Class *owner = n ? n->klass : NULL;
    Id flags = 0;
    if (defaults) flags = 9;
    else if (owner) flags = (n->constructor ? 5 : n->method->needs_self ? 1 : 0) |
                            (n->private_member ? 2 : 0);
    Id result = !n || defaults || n->constructor ? NONE : annotation(n->type);
    memset(&fn, 0, sizeof fn);
    fn.constructor = n && n->constructor;
    fn.start = code.size;
    fn.id = functions.count++;
    fn.last_location = ABSENT;
    for (Node *a = n ? n->args : NULL; a; a = a->next) fn.arity++;
    fn.receiver = flags & 1 ? fn.arity : ABSENT;
    temps(slots + (flags & 1));
    for (Node *a = n ? n->args : NULL; a; a = a->next) declare(a);
    if (flags & 1)
        fn.locals[fn.receiver] = (Local){descriptor(owner->name), 0, stripped ? 0 : text("this")+1, 0};
    if (defaults) {
        for (Node *m = n->body; m; m = m->next) {
            if (m->form != ASSIGN) continue;
            line(m->token);
            Id saved = fn.top, value = evaluate(m->left);
            op(0x63, 0); arg(fn.receiver); arg(text(m->token->text)); arg(value);
            fn.top = saved;
        }
    } else statements(root, NULL);
    if (main_fn) {
        if (main_fn->args) fail(main_fn->token->offset, "automatic main takes no arguments");
        op(0x50, 0); arg(ABSENT); arg(main_fn->entry); window(0, 0);
    }
    // Every branch to the function end targets a real instruction.
    if (result && result != NONE) { op(0x92, 2); arg(text("missing result")); }
    else op(1, 0);
    word(&functions, text(!n ? "<entry>" : defaults ? "<defaults>" : n->token->text));
    word(&functions, owner ? class_id(owner) : ABSENT);
    number(&functions, flags, 2);
    number(&functions, fn.arity, 2);
    word(&functions, fn.peak);
    word(&functions, result);
    word(&functions, n ? annotation(n->effect) : 0);
    word(&functions, fn.start);
    word(&functions, pc());
    for (Id i = 0; i < fn.peak; i++) {
        Local l = fn.locals[i];
        word(&functions, l.type);
        word(&functions, l.flags);
        if (l.name) {
            word(&symbols, fn.id); word(&symbols, i); word(&symbols, l.start);
            word(&symbols, pc()); word(&symbols, l.name-1);
            symbols.count++;
        }
    }
}

static void emit_class(Node *n) {
    Class *c = n->klass;
    descriptor(c->name);
    word(&classes, text(c->name));
    word(&classes, c->parent ? 1 : 0);
    if (c->parent) word(&classes, class_id(c->parent));
    word(&classes, c->count);
    for (Field *f = c->fields; f; f = f->next) {
        word(&classes, text(f->name));
        word(&classes, descriptor(f->annotation));
        word(&classes, f->immutable | (f->private_member << 1));
    }
    Id count = 1;
    for (Node *m = n->body; m; m = m->next) if (m->form == FUNCTION) count++;
    word(&classes, count);
    word(&classes, n->entry);
    function(n, NULL, 0, NULL);
    for (Node *m = n->body; m; m = m->next) {
        if (m->form != FUNCTION) continue;
        word(&classes, m->entry);
        function(m, m->body, m->slot_count, NULL);
    }
}

static void generate(Node *root, int slots, const char *path) {
    for (int i = 0; i < 7; i++) if (sections[i] != &code) word(sections[i], 0);
    Node *main_fn = NULL;
    int id = 1;
    for (Node *n = root; n; n = n->next) {
        if (n->form == FUNCTION) {
            n->entry = id++;
            if (!strcmp(n->token->text, "main")) main_fn = n;
        } else if (n->form == CLASS) {
            n->entry = id++;
            owners[classes.count++] = n->klass;
            for (Node *m = n->body; m; m = m->next)
                if (m->form == FUNCTION) m->entry = id++;
        }
    }
    function(NULL, root, slots, main_fn);
    for (Node *n = root; n; n = n->next) {
        if (n->form == FUNCTION) function(n, n->body, n->slot_count, NULL);
        if (n->form == CLASS) emit_class(n);
    }
    if (!stripped) {
        const char *file = strrchr(path, '/');
        word(&debug, 1); word(&debug, text(file ? file+1 : path)); word(&debug, ABSENT);
        word(&debug, locations.count);
        append(&debug, locations.bytes.data, locations.size);
        word(&debug, symbols.count);
        append(&debug, symbols.bytes.data, symbols.size);
    }
    for (int i = 0; i < 7; i++)
        if (sections[i] != &code) patch(sections[i], 0, sections[i]->count);
}

static int write_image(const char *path, const char *output) {
    static Section header;
    Id count = stripped ? 7 : 8;
    Id offset = 32 + 24*count;
    append(&header, "BBVM", 4);
    number(&header, 0, 2); number(&header, 1, 2);
    word(&header, 0); word(&header, count); word(&header, 32); word(&header, 0);
    number(&header, 0, 8);
    for (Id i = 0; i < count; i++) {
        word(&header, i+1); word(&header, i < 7);
        number(&header, offset, 8); number(&header, sections[i]->size, 8);
        offset += sections[i]->size;
    }
    if (offset > MAX_FILE) fail(-1, "bytecode image too large");
    patch(&header, 24, offset);
    struct stat src, dst;
    if (!stat(output, &dst) && (!S_ISREG(dst.st_mode) ||
        (!stat(path, &src) && src.st_dev == dst.st_dev && src.st_ino == dst.st_ino)))
        fail(-1, "output must be a regular file distinct from source");
    static Buffer temporary;
    char *tmp = reserve(&temporary, strlen(output)+12, 1, -1);
    memcpy(tmp, output, strlen(output));
    memcpy(tmp + strlen(output), ".tmp.XXXXXX", sizeof ".tmp.XXXXXX");
    int fd = mkstemp(tmp);
    if (fd < 0) { perror(output); return 1; }
    FILE *out = fdopen(fd, "wb");
    if (!out) { perror(output); close(fd); unlink(tmp); return 1; }
    bool ok = fwrite(header.bytes.data, 1, header.size, out) == header.size;
    for (Id i = 0; ok && i < count; i++) {
        Section *s = sections[i];
        ok = fwrite(s->bytes.data, 1, s->size, out) == s->size;
    }
    if (fclose(out) || !ok) { perror(output); unlink(tmp); return 1; }
    char error[256];
    BBImage *image = bb_load(tmp, error, sizeof error);
    if (!image) {
        fprintf(stderr, "%s: bytecode verification failed: %s\n", path, error);
        unlink(tmp);
        return 1;
    }
    bb_free(image);
    if (rename(tmp, output)) { perror(output); unlink(tmp); return 1; }
    return 0;
}

int build_image(Node *root, int slots, const char *source, const char *path,
                const char *output, int strip) {
    source_text = source;
    stripped = strip;
    generate(root, slots, path);
    return write_image(path, output);
}
