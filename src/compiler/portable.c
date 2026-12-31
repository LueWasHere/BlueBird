#define _XOPEN_SOURCE 700
#include "bytecode/opcodes.h"
#include "compiler/modules.h"
#include "compiler/portable.h"
#include "bytecode/image.h"
#include "core/storage.h"
#include "diagnostics/error.h"
#include "runtime/class.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cli/output.h"

typedef uint32_t Id;
#define ABSENT UINT32_MAX
#define NONE (ABSENT-1)
enum { LIMIT = 4096, MAX_FILE = 16 << 20 };
typedef struct { Buffer bytes; Id size, count; } Section;
static Section pool, types, globals, functions, classes, code, handlers, debug, locations, symbols;
static Section *sections[] = {&pool,&types,&globals,&functions,&classes,&code,&handlers,&debug};
static BuildOptions options;
static bool direct, callables, preserve_arguments, uses_pairs;
static Buffer declarations;
// Keep call sites even for stripped builds. The verifier knows which local
// aliases are still provably bound after control-flow joins and side effects.
typedef struct { Id function, pc; Token *token; } CallSite;
static Buffer call_sites;
static size_t call_count;

static void report_call_error(const char *error) {
    unsigned function;
    size_t pc;
    int start = 0;
    if (sscanf(error, "byte %*u, function %u, pc %zu: %n", &function, &pc, &start) != 2 || !start)
        return;
    const char *message = error + start;
    if (strcmp(message, "wrong argument count") && strcmp(message, "capture of none") &&
        strcmp(message, "expected callable")) return;
    CallSite *sites = call_sites.data;
    for (size_t i = 0; i < call_count; i++) {
        if (sites[i].function != function || sites[i].pc != pc) continue;
        Token *t = sites[i].token;
        select_module(t->module);
        fail(t->offset, "%s", message);
    }
}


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

// Keep offsets, not pointers: appending a constant can relocate the pool.
// Bucket chains use one-based indices so zero denotes an empty bucket.
typedef struct { Id offset, size, next; } PoolEntry;
static Buffer entries;
static Id buckets[16384];

static Id intern(Id start) {
    const unsigned char *bytes = (unsigned char *)pool.bytes.data + start;
    Id size = pool.size - start;
    uint32_t hash = 2166136261u;
    for (Id i = 0; i < size; i++) hash = (hash ^ bytes[i]) * 16777619u;
    Id *head = &buckets[hash % (sizeof buckets / sizeof *buckets)];
    PoolEntry *items = entries.data;
    for (Id link = *head; link; link = items[link-1].next) {
        PoolEntry entry = items[link-1];
        if (entry.size == size && !memcmp((unsigned char *)pool.bytes.data + entry.offset, bytes, size)) {
            pool.size = start;
            return link - 1;
        }
    }
    items = reserve(&entries, pool.count + 1, sizeof *items, -1);
    items[pool.count] = (PoolEntry){start, size, *head};
    *head = pool.count + 1;
    return pool.count++;
}

static Id text(const char *name) {
    Id start = pool.size;
    size_t len = strlen(name);
    number(&pool, 15, 1);
    word(&pool, len);
    append(&pool, name, len);
    return intern(start);
}

static Id literal(Token *t, Id *mode) {
    *mode = 2;
    Id start = pool.size;
    if (t->kind == STRING) return text(t->literal);
    if (t->kind == NAME) {
        number(&pool, 1, 1);
        number(&pool, !strcmp(t->text, "true"), 1);
    } else {
        Number v = numeric_literal(t->text, t->offset);
        // Mode 3 sign-extends an immediate without reading a pool entry.
        if (options.release && v.type == INT && v.number >= INT32_MIN && v.number <= INT32_MAX) {
            *mode = 3;
            return (Id)v.number;
        }
        uint64_t bits;
        if (v.type == REAL) memcpy(&bits, &v.real, sizeof bits);
        else bits = v.type == U64 ? v.wide : (uint64_t)v.number;
        number(&pool, v.type == REAL ? 11 : v.type == U64 ? 9 : 5, 1);
        number(&pool, bits, 8);
    }
    return intern(start);
}

static Class *owners[LIMIT];
static Id class_id(Class *owner) {
    for (Id i = 0; i < classes.count; i++) if (owners[i] == owner) return i;
    fail(-1, "unresolved class");
}

static Id descriptor(const char *name) {
    static const char *named[LIMIT];
    if (!name) return 0;
    if (!strcmp(name, "none")) return NONE;
    if (!strcmp(name, "Error")) return 18;
    Type t = type_name(name);
    if (t == CALLABLE || t == RESOURCE_TYPE || t == BYTES_TYPE) callables = true;
    if (t) return wire_type(t);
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

static Id annotation(Token *t) {
    if (!t) return 0;
    if (strcmp(t->text, "none")) validate_type(t->text, t->offset);
    return descriptor(t->text);
}

typedef struct { Id type, flags, name, start; } Local;
static struct {
    Id id, start, arity, receiver, result, top, peak, last_location;
    bool constructor;
    Local locals[LIMIT];
    Id active[LIMIT], active_count;
    bool *protected_slots;
} fn;
static Id pc(void) { return code.size - fn.start; }
static Id local_slot(Id id) {
    return id + (fn.receiver != ABSENT && id >= fn.arity);
}

static Id slot(Node *n) { return local_slot(n->slot); }

static Id temps(Id count) {
    if (count > LIMIT - fn.top) fail(-1, "portable frame exceeds 4096 slots");
    Id base = fn.top;
    fn.top += count;
    if (fn.peak < fn.top) fn.peak = fn.top;
    return base;
}

static void line(Token *t) {
    if (options.strip || options.no_map) return;
    int col = t->column ? t->column : 1;
    if (fn.last_location == pc() && locations.count) {
        patch(&locations, locations.size - 12, t->module);
        patch(&locations, locations.size - 8, t->line);
        patch(&locations, locations.size - 4, col);
        return;
    }
    fn.last_location = pc();
    word(&locations, fn.id);
    word(&locations, pc());
    word(&locations, t->module);
    word(&locations, t->line);
    word(&locations, col);
    locations.count++;
}

static void op(Id opcode, Id modes) { number(&code, opcode | (modes << 8), 2); }
static void arg(Id x) { word(&code, x); }
static void move(Id d, Id src, Id mode) { op(BB_OP_MOV, mode << 2); arg(d); arg(src); }
static void branch(Id target) { op(BB_OP_JMP, 0); arg(target); }
static Id jump(Id opcode, Id cond) {
    op(opcode, 0);
    if (opcode != BB_OP_JMP) arg(cond);
    arg(0);
    return code.size-4;
}

static void declare(Node *n) {
    Id t = n->form == CATCH ? 0 : annotation(n->type);
    Id i = slot(n);
    fn.locals[i] = (Local){t, n->immutable, options.strip ? 0 : text(n->token->text)+1, pc()};
    if (n->shared) {
        n->entry = globals.count++;
        word(&globals, text(n->token->text));
        word(&globals, t);
        word(&globals, n->immutable);
    }
}

static void reset(Id id) { op(BB_OP_RESET, 0); arg(id); }
static void expression(Node *n, Id d);
static Id evaluate(Node *n) {
    Id d = temps(1);
    expression(n, d);
    return d;
}

static Id arguments(Node *args, Id *count, bool preserve) {
    *count = 0;
    for (Node *a = args; a; a = a->next) (*count)++;
    if (!*count) return 0;
    Id base = temps(*count), i = base;
    for (Node *a = args; a; a = a->next, i++) {
        if (a->form == ADDRESS_OF) {
            if (!preserve) fail(a->token->offset, "inline ref requires a reference parameter");
            reset(i);
            op(BB_OP_REF, 0); arg(i); arg(slot(a));
        } else if (preserve && a->form == READ) {
            reset(i);
            op(BB_OP_PREP_ARG, a->global ? 4 : 0);
            arg(i);
            arg(a->global ? (Id)a->binding->entry : slot(a));
        } else if (preserve && (a->form == CALL || a->form == INDIRECT || a->form == METHOD)) {
            // A function can return a reference. Prepare it before a later
            // argument has a chance to modify its target.
            Id temp = temps(1);
            a->retain_ref = 1;
            expression(a, temp);
            reset(i);
            op(BB_OP_PREP_ARG, 0); arg(i); arg(temp);
            fn.top = temp;
        } else expression(a, i);
    }
    return base;
}

static void window(Id base, Id count) { arg(base); number(&code, count, 2); }

/* Hold the selected instance across argument and assignment evaluation.
   MOV would clone it. Keeping only its slot would follow later rebinding. */
static Id receiver(Node *n) {
    if (n->form == THIS) return fn.receiver;
    if (n->form == READ && !n->global) {
        Id held = temps(1);
        reset(held);
        line(n->token);
        op(BB_OP_BORROW_RECEIVER, 0); arg(held); arg(slot(n));
        return held;
    }
    if (n->form == MEMBER) {
        Id parent = receiver(n->left);
        Id child = temps(1);
        reset(child);
        line(n->token);
        op(BB_OP_BORROW_FIELD, 0); arg(child); arg(parent); arg(text(n->token->text));
        return child;
    }
    return evaluate(n);
}

/* A binding's initializer cannot predict its value at a later read. */
static bool literal_string(Node *n) {
    return (n->form == LITERAL && n->token->kind == STRING) ||
           (n->form == CAST && !strcmp(n->token->text, "string"));
}

static bool numeric_expr(Node *n) {
    if (n->form == LITERAL) return n->token->kind == NUMBER;
    if (n->form == READ && !n->global) {
        Id type = fn.locals[slot(n)].type;
        return type >= 2 && type <= 13;
    }
    if (n->form == BINARY) {
        int k = n->token->kind;
        return k == '-' || k == '*' || k == '/' || k == '%';
    }
    return false;
}

static bool non_numeric_literal(Node *n) {
    return n->form == LITERAL && n->token->kind != NUMBER;
}

static Id binary(Node *n) {
    switch (n->token->kind) {
    case '+':
        if (literal_string(n->left) && literal_string(n->right)) return BB_OP_CONCAT;
        if ((numeric_expr(n->left) && !non_numeric_literal(n->right)) ||
            (numeric_expr(n->right) && !non_numeric_literal(n->left))) return BB_OP_ADD;
        return BB_OP_ADD_DYNAMIC;
    case '-': return BB_OP_SUB;
    case '*': return BB_OP_MUL;
    case '/': return BB_OP_DIV;
    case '%': return BB_OP_MOD;
    case EQ: return BB_OP_EQ;
    case NE: return BB_OP_NE;
    case '<': return BB_OP_LT;
    case LE: return BB_OP_LE;
    case '>': return BB_OP_GT;
    case GE: return BB_OP_GE;
    default: fail(n->token->offset, "unsupported binary operator");
    }
}

/* Check whether a direct operand (local slot or literal) satisfies verifier
   type rules for the given opcode so runtime error tests are never rejected. */
static bool local_ok_for_op(Id opcode, Id type, bool first) {
    if (!type) return true;
    if (opcode >= BB_OP_ADD && opcode <= BB_OP_POS) return type >= 2 && type <= 13;
    if (opcode == BB_OP_ADD_DYNAMIC) return type >= 2 && type <= 15;
    if (opcode == BB_OP_CONCAT) return type == 15;
    if (opcode == BB_OP_NOT || opcode == BB_OP_JT || opcode == BB_OP_JF) return type == 1;
    if (opcode == BB_OP_INDEX || opcode == BB_OP_LEN)
        return !first || type == 15 || type == 16 || type == 17 || type == 26;
    if (opcode == BB_OP_GET) return !first || type >= 256 || type == 18;
    return true;
}

static bool literal_ok_for_op(Id opcode, Token *t, bool first) {
    if (opcode >= BB_OP_ADD && opcode <= BB_OP_POS) return t->kind == NUMBER;
    if (opcode == BB_OP_ADD_DYNAMIC) return t->kind == NUMBER || t->kind == STRING;
    if (opcode == BB_OP_CONCAT) return t->kind == STRING;
    if (opcode == BB_OP_NOT || opcode == BB_OP_JT || opcode == BB_OP_JF) return t->kind == NAME;
    if (opcode == BB_OP_INDEX || opcode == BB_OP_LEN) return !first || t->kind == STRING;
    if (opcode == BB_OP_GET) return !first;
    return true;
}

static Id direct_operand(Node *n, Id opcode, bool first, bool can_read_local, Id *mode) {
    if (n->form == LITERAL && literal_ok_for_op(opcode, n->token, first))
        return literal(n->token, mode);
    if (can_read_local && n->form == READ && !n->global) {
        Id local = slot(n);
        if (local_ok_for_op(opcode, fn.locals[local].type, first)) {
            *mode = 0;
            return local;
        }
    }
    if (can_read_local && n->form == THIS && local_ok_for_op(opcode, fn.locals[fn.receiver].type, first)) {
        *mode = 0;
        return fn.receiver;
    }
    *mode = 0;
    return evaluate(n);
}

static bool terminates(Node *n) {
    if (!n) return false;
    while (n->next) n = n->next;
    return n->form == RETURN || n->form == BREAK || n->form == CONTINUE ||
           n->form == THROW || n->form == PANIC;
}

/* True when evaluating n cannot call user code or mutate a binding. Used to
   avoid copying a plain variable into a temporary before a pure operand. */
static bool pure(Node *n) {
    if (!n) return true;
    switch (n->form) {
    case LITERAL: case READ: case THIS: case CLASS_NAME: return true;
    case UNARY: case LENGTH: case CAST: return pure(n->left);
    case BINARY: case INDEX: return pure(n->left) && pure(n->right);
    case MEMBER: return pure(n->left);
    case CONDITIONAL: return pure(n->left) && pure(n->right) && pure(n->otherwise);
    case AND: case OR: return pure(n->left) && pure(n->right);
    case ARRAY: case MAP:
        for (Node *arg = n->args; arg; arg = arg->next)
            if (!pure(arg)) return false;
        return true;
    default: return false;
    }
}

static bool is_boolean_expr(Node *n) {
    if (!n) return false;
    if (n->form == LITERAL && n->token->kind == NAME) return true;
    if (n->form == AND || n->form == OR) return true;
    if (n->form == UNARY && n->token->kind != '-' && n->token->kind != '+') return true;
    if (n->form == BINARY) {
        int k = n->token->kind;
        return k == EQ || k == NE || k == '<' || k == LE || k == '>' || k == GE;
    }
    return false;
}

static void link_cond(Id opcode, Id cond, Id mode, Id *head) {
    op(opcode, mode); arg(cond); arg(*head);
    *head = code.size - 4;
}

static void resolve_jumps(Id at);
static void branch_true(Node *n, Id *true_jumps);

static void branch_false(Node *n, Id *false_jumps) {
    Id saved = fn.top;
    if (n->form == AND) {
        branch_false(n->left, false_jumps);
        branch_false(n->right, false_jumps);
    } else if (n->form == OR) {
        Id true_jumps = 0;
        branch_true(n->left, &true_jumps);
        branch_false(n->right, false_jumps);
        resolve_jumps(true_jumps);
    } else if (n->form == UNARY && n->token->kind != '-' && n->token->kind != '+') {
        branch_true(n->left, false_jumps);
    } else {
        Id mc = 0;
        Id cond = direct_operand(n, BB_OP_JF, true, true, &mc);
        line(n->token);
        link_cond(BB_OP_JF, cond, mc, false_jumps);
    }
    fn.top = saved;
}

static void branch_true(Node *n, Id *true_jumps) {
    Id saved = fn.top;
    if (n->form == OR) {
        branch_true(n->left, true_jumps);
        branch_true(n->right, true_jumps);
    } else if (n->form == AND) {
        Id false_jumps = 0;
        branch_false(n->left, &false_jumps);
        branch_true(n->right, true_jumps);
        resolve_jumps(false_jumps);
    } else if (n->form == UNARY && n->token->kind != '-' && n->token->kind != '+') {
        branch_false(n->left, true_jumps);
    } else {
        Id mc = 0;
        Id cond = direct_operand(n, BB_OP_JT, true, true, &mc);
        line(n->token);
        link_cond(BB_OP_JT, cond, mc, true_jumps);
    }
    fn.top = saved;
}

/* Each expression owns its temporaries until its destination is complete.
   Argument windows are reserved before lowering any nested calls. */
static void warn_receiver(Node *call) {
    Node *receiver = call->left;
    Node *origin = receiver;
    if (receiver->form == READ && receiver->global) {
        Node *binding = receiver->binding;
        if (!binding || binding->mutated || binding->addressed || binding->form != ASSIGN) return;
        origin = binding->left;
    }
    if (!origin || origin->form != CONSTRUCT) return;
    for (Class *c = origin->klass; c; c = c->parent) {
        for (Method *m = c->methods; m; m = m->next) {
            if (strcmp(m->name, call->token->text)) continue;
            if (m->writes_self)
                diagnostic_warning(call->token->offset,
                    "method writes to a temporary copy, update a local and write it back");
            return;
        }
    }
}

static void expression(Node *n, Id d) {
    Id saved = fn.top, x, y, base, count;
    Token *t = n->token;
    switch (n->form) {
    case LITERAL:
        x = literal(t, &y);
        move(d, x, y);
        break;
    case READ:
        if (n->global) move(d, n->binding->entry, 1);
        else move(d, slot(n), 0);
        break;
    case ADDRESS_OF: fail(t->offset, "inline ref requires a reference parameter");
    case THIS: move(d, fn.receiver, 0); break;
    case FUNCTION_VALUE:
        callables = true;
        op(BB_OP_LOAD_FUNCTION, 0); arg(d); arg(n->function->provider != NULL); arg(n->function->entry);
        break;
    case CLASS_NAME: op(BB_OP_CLASS, 0); arg(d); arg(class_id(n->klass)); break;
    case FILE_OPEN:
        x = evaluate(n->left);
        y = evaluate(n->right);
        line(t);
        callables = true; // OPEN_FILE is part of the experimental 0.2 profile.
        op(BB_OP_OPEN_FILE, 0); arg(d); arg(descriptor("IOError")); arg(x); arg(y);
        break;
    case FILE_READ: case FILE_WRITE: case FILE_APPEND:
        x = evaluate(n->left);
        y = n->right ? evaluate(n->right) : 0;
        line(t);
        op(n->form == FILE_READ ? BB_OP_READ_FILE : n->form == FILE_WRITE ? BB_OP_WRITE_FILE : BB_OP_APPEND_FILE, 0);
        arg(d); arg(x);
        if (n->right) arg(y);
        break;
    case MAKE_ERROR: case MEMBER: {
        Id mx = 0;
        if (n->form == MEMBER) x = direct_operand(n->left, BB_OP_GET, true, true, &mx);
        else x = evaluate(n->left);
        line(t);
        if (n->form == MEMBER) { op(BB_OP_GET, mx << 2); arg(d); arg(x); arg(text(t->text)); }
        else { op(BB_OP_ERROR, 0); arg(d); arg(descriptor(t->text)); arg(x); }
        break;
    }
    case ARRAY: case MAP:
        base = arguments(n->args, &count, false);
        line(t);
        op(n->form == ARRAY ? BB_OP_LIST : BB_OP_DICT, 0);
        arg(d); window(base, count);
        break;
    case METHOD: case SUPER_INIT: case CONSTRUCT: case INDIRECT: case CALL:
        x = 0;
        if (options.check && n->form == METHOD) warn_receiver(n);
        if (options.check && n->form == CALL && !n->function->token->module &&
            !strcmp(n->token->text, "main"))
            diagnostic_warning(t->offset, "explicit call does not suppress automatic main invocation");
        if (n->form == METHOD && n->left->form != SUPER) x = receiver(n->left);
        if (n->form == INDIRECT && n->left) x = evaluate(n->left);
        else if (n->form == CONSTRUCT || n->form == INDIRECT) {
            x = temps(1);
            if (n->klass) { op(BB_OP_CLASS, 0); arg(x); arg(class_id(n->klass)); }
            else if (n->global) move(x, n->binding->entry, 1);
            else move(x, slot(n), 0);
        }
        base = arguments(n->args, &count, preserve_arguments);
        line(t);
        if (n->form == CALL) {
            op(n->function->provider ? BB_OP_CALL_EXTERNAL : BB_OP_CALL, 0); arg(n->discard ? ABSENT : d); arg(n->function->entry);
        } else if (n->form == INDIRECT && preserve_arguments) {
            callables = true;
            CallSite *sites = reserve(&call_sites, call_count + 1, sizeof *sites, t->offset);
            sites[call_count++] = (CallSite){fn.id, pc(), t};
            op(BB_OP_CALL_INDIRECT, 0); arg(n->discard ? ABSENT : d); arg(x);
        } else if (n->form == METHOD) {
            bool super = n->left->form == SUPER;
            op(super ? BB_OP_SUPER : BB_OP_INVOKE, 0); arg(n->discard ? ABSENT : d);
            arg(super ? class_id(n->left->klass) : x); arg(text(t->text));
        } else if (n->form == SUPER_INIT) { op(BB_OP_BASE, 0); arg(class_id(n->klass)); }
        else { op(BB_OP_NEW, 0); arg(d); arg(x); }
        window(base, count);
        if ((n->form == CALL || n->form == INDIRECT || n->form == METHOD) && !n->discard && !n->retain_ref) {
            if (n->form != CALL || (!n->function->provider && n->function->returns_ref))
                move(d, d, 0);
        }
        break;
    case CAST: {
        Id mx = 0;
        x = direct_operand(n->left, BB_OP_CAST, true, true, &mx);
        y = descriptor(t->text);
        if (y == 16) callables = true;
        else if (y > 15 && y != 26) fail(t->offset, "cast requires scalar target");
        line(t);
        op(BB_OP_CAST, mx << 2); arg(d); arg(y); arg(x);
        break;
    }
    case DICT_KEYS: case DEBUG_REPR:
        x = evaluate(n->left);
        line(t);
        op(n->form == DICT_KEYS ? BB_OP_KEYS : BB_OP_REPR, 0); arg(d); arg(x);
        break;
    case SEARCH_EQ:
        x = evaluate(n->left);
        y = evaluate(n->right);
        line(t);
        op(BB_OP_SEARCH_EQ, 0); arg(d); arg(x); arg(y);
        break;
    case UNARY: case LENGTH: {
        if (n->form == LENGTH && n->left->form == LITERAL && n->left->token->kind == STRING) {
            move(d, (Id)strlen(n->left->token->literal), 3);
            break;
        }
        Id opc = n->form == LENGTH ? BB_OP_LEN : t->kind == '-' ? BB_OP_NEG : t->kind == '+' ? BB_OP_POS : BB_OP_NOT;
        Id mx = 0;
        x = direct_operand(n->left, opc, true, true, &mx);
        line(t);
        op(opc, mx << 2);
        arg(d); arg(x);
        break;
    }
    case INDEX: case BINARY: {
        Id opc = n->form == INDEX ? BB_OP_INDEX : binary(n);
        Id mx = 0, my = 0;
        x = direct_operand(n->left, opc, true, pure(n->right), &mx);
        y = direct_operand(n->right, opc, false, true, &my);
        line(t);
        op(opc, (mx << 2) | (my << 4)); arg(d); arg(x); arg(y);
        break;
    }
    case CONDITIONAL: {
        Id false_jumps = 0;
        branch_false(n->left, &false_jumps);
        expression(n->right, d);
        y = jump(BB_OP_JMP, 0);
        resolve_jumps(false_jumps);
        expression(n->otherwise, d);
        patch(&code, y, pc());
        break;
    }
    case AND: case OR:
        expression(n->left, d);
        x = jump(n->form == AND ? BB_OP_JF : BB_OP_JT, d);
        expression(n->right, d);
        if (!is_boolean_expr(n->right)) {
            line(t);
            op(BB_OP_NOT, 0); arg(d); arg(d);
            op(BB_OP_NOT, 0); arg(d); arg(d);
        }
        patch(&code, x, pc());
        break;
    default: fail(t->offset, "unsupported portable expression");
    }
    fn.top = saved;
}

// RESET drops a frame root without overwriting any escaped reference cell.
static void track_local(Node *n) {
    if (!n || !n->declaration || n->shared || n->global) return;
    Id i = slot(n);
    if (!n->addressed && fn.locals[i].type && fn.locals[i].type <= 13) return;
    if (!n->addressed && !n->mutated && n->left && numeric_expr(n->left)) return;
    fn.active[fn.active_count++] = i;
    if (fn.protected_slots) fn.protected_slots[i] = true;
}

static void clear_locals(Id saved) {
    for (Id i = saved; i < fn.active_count; i++) reset(fn.active[i]);
}

typedef struct { Id breaks, continues, active; } Loop;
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

/* Export the binding once. All subsequent entry writes use the same
   cell as explicit STORE_GLOBAL writes from other functions. */
static void link_global(Node *n) {
    if (n->shared) {
        op(BB_OP_LINK_GLOBAL, 0); arg(n->entry); arg(slot(n));
    }
}

static void assignment(Node *n, Id src) {
    line(n->token);
    if (n->global) {
        op(BB_OP_STORE_GLOBAL, 0); arg(n->binding->entry); arg(src);
        return;
    }
    if (n->declaration) { declare(n); reset(slot(n)); }
    move(slot(n), src, 0);
    link_global(n);
}

static void statements(Node *root, Loop *outer);

static void pair_loop(Node *n) {
    uses_pairs = true;
    Loop loop = {.active=fn.active_count};
    Id items = local_slot(n->limit);
    if (fn.protected_slots) fn.protected_slots[items] = true;
    expression(n->left, items);
    line(n->token);
    op(BB_OP_PAIRS, 0); arg(items); arg(items);
    Id index = temps(1), limit = temps(1), cond = temps(1);
    move(index, 0, 3);
    op(BB_OP_LEN, 0); arg(limit); arg(items);
    Id begin = pc();
    op(BB_OP_LT, 0); arg(cond); arg(index); arg(limit);
    Id end = jump(BB_OP_JF, cond);
    for (Node *part = n; part; part = part->args) {
        if (part->declaration) {
            line(part->token);
            declare(part);
            reset(slot(part));
            op(BB_OP_INDEX, 0); arg(slot(part)); arg(items); arg(index);
            if (fn.protected_slots) fn.protected_slots[slot(part)] = true;
        }
        op(BB_OP_ADD, 48); arg(index); arg(index); arg(1);
    }
    statements(n->body, &loop);
    resolve_jumps(loop.continues);
    branch(begin);
    patch(&code, end, pc());
    resolve_jumps(loop.breaks);
    for (Node *part = n; part; part = part->args)
        if (part->declaration) reset(slot(part));
    reset(items);
}

static void repeat(Node *n) {
    if (n->form == EACH && n->args) {
        pair_loop(n);
        return;
    }
    Loop loop = {.active=fn.active_count};
    Id begin = pc(), cond, index = 0, limit = 0;
    bool direct_iter = false;
    if (n->form == WHILE) {
        Id exits = 0;
        branch_false(n->left, &exits);
        line(n->token);
        statements(n->body, &loop);
        resolve_jumps(loop.continues);
        branch(begin);
        resolve_jumps(exits);
        resolve_jumps(loop.breaks);
        return;
    }
    declare(n);
    if (n->form == LOOP) {
        direct_iter = !n->addressed && !n->shared && !n->mutated &&
                      !n->immutable && !n->type && n->referenced;
        if (direct_iter) {
            index = slot(n);
            expression(n->left, index);
        } else index = evaluate(n->left);
        limit = evaluate(n->right);
        line(n->token);
        op(BB_OP_RANGE_CHECK, 0); arg(index); arg(limit);
    } else {
        Id items = slot(n) + 1;
        expression(n->left, items);
        op(BB_OP_SNAPSHOT, 0); arg(items); arg(items);
        index = temps(1);
        move(index, 0, 3);
        limit = temps(1);
        op(BB_OP_LEN, 0); arg(limit); arg(items);
    }
    begin = pc();
    cond = temps(1);
    op(BB_OP_LT, 0); arg(cond); arg(index); arg(limit);
    Id end = jump(BB_OP_JF, cond);
    line(n->token);
    // Detach a promoted iterator cell on each successful iteration. When the
    // iterator is unused or held directly in its own slot, skip reset and copy.
    bool dead = n->form == LOOP && !n->type && !n->addressed && !n->shared && !n->referenced;
    bool skip_reset = dead || direct_iter ||
                      (n->form == EACH && !n->addressed && !n->shared && !n->immutable && !n->type);
    if (n->form != WHILE && !skip_reset) reset(slot(n));
    if (n->form == LOOP && !dead && !direct_iter) move(slot(n), index, 0);
    if (n->form == EACH) {
        op(BB_OP_INDEX, 0); arg(slot(n)); arg(slot(n)+1); arg(index);
    }
    statements(n->body, &loop);
    resolve_jumps(loop.continues);
    if (n->form != WHILE) {
        op(BB_OP_ADD, 48); arg(index); arg(index); arg(1);
    }
    branch(begin);
    patch(&code, end, pc());
    resolve_jumps(loop.breaks);
}

static void guarded(Node *n, Loop *loop) {
    Id start = pc(), exits = 0;
    bool touched[LIMIT] = {0};
    bool *parent = fn.protected_slots;
    fn.protected_slots = touched;
    op(0, 0);
    statements(n->body, loop);
    fn.protected_slots = parent;
    if (parent)
        for (Id i = 0; i < fn.top; i++) parent[i] |= touched[i];
    Id end = pc();
    link_jump(&exits);
    for (Node *h = n->otherwise; h; h = h->next) {
        declare(h);
        word(&handlers, fn.id); word(&handlers, start); word(&handlers, end);
        word(&handlers, pc()); word(&handlers, h->type ? annotation(h->type) : 18);
        word(&handlers, slot(h));
        handlers.count++;
        // Unwinding bypasses ordinary scope exits inside the protected block.
        for (Id i = 0; i < fn.top; i++) if (touched[i]) reset(i);
        Id saved = fn.active_count;
        track_local(h);
        statements(h->body, loop);
        clear_locals(saved);
        fn.active_count = saved;
        link_jump(&exits);
    }
    resolve_jumps(exits);
}

static void update_collection(Node *n) {
    Id opc = n->through_ref ? (n->right ? BB_OP_PUT_REF : BB_OP_APPEND_REF)
                            : (n->right ? BB_OP_PUT : BB_OP_APPEND);
    Id mf = 0, ms = 0;
    // PUT fast paths take a slot index. A literal index would otherwise
    // force every iteration through the generic interpreter.
    bool index_slot = opc == BB_OP_PUT && n->left->form == LITERAL &&
                      n->left->token->kind == NUMBER && fn.top < LIMIT - 1 &&
                      (n->right->form == READ || n->right->form == LITERAL);
    Id first = index_slot ? evaluate(n->left) : direct_operand(n->left, opc, true, pure(n->right), &mf);
    Id second = n->right ? direct_operand(n->right, opc, false, true, &ms) : 0;
    Id dest = slot(n);
    Id modes = (mf << 2) | (ms << 4);
    line(n->token);
    if (n->through_ref) {
        op(opc, modes); arg(dest); arg(first);
        if (n->right) arg(second);
        return;
    }

    // Legacy PUT and APPEND follow aliases. Update a value temporary and
    // replace the named binding only after the collection operation succeeds.
    // Bindings that can never hold a reference cell update in place.
    if (!n->binding->addressed && !n->binding->shared) {
        op(opc, modes); arg(dest); arg(first);
        if (n->right) arg(second);
        return;
    }
    Id copy = temps(1);
    move(copy, dest, 0);
    op(opc, modes); arg(copy); arg(first);
    if (n->right) arg(second);
    move(dest, copy, 0);
}

static void statements(Node *root, Loop *outer) {
    Id scope = fn.active_count;
    for (Node *n = root; n; n = n->next) {
        if (n->form == FUNCTION || n->form == CLASS) continue;
        line(n->token);
        Id saved = fn.top, x, y;
        switch (n->form) {
        case IF: {
            Id exits = 0;
            Node *arm = n;
            do {
                Id false_jumps = 0;
                branch_false(arm->left, &false_jumps);
                fn.top = saved;
                statements(arm->body, outer);
                if (arm->otherwise && !terminates(arm->body)) link_jump(&exits);
                resolve_jumps(false_jumps);
                arm = arm->otherwise;
            } while (arm && arm->form == IF && !arm->next);
            statements(arm, outer);
            resolve_jumps(exits);
            break;
        }
        case LOOP: case EACH: case WHILE: repeat(n); break;
        case BREAK: case CONTINUE:
            if (!outer) fail(n->token->offset, "outside loop");
            clear_locals(outer->active);
            link_jump(n->form == BREAK ? &outer->breaks : &outer->continues);
            break;
        case TRY: guarded(n, outer); break;
        case THROW: case PANIC:
            x = evaluate(n->left);
            line(n->token);
            op(n->form == THROW ? BB_OP_THROW : BB_OP_PANIC, 0); arg(x);
            break;
        case PRINT:
            x = arguments(n->args, &y, false);
            op(BB_OP_SERVICE, 0); number(&code, 0, 2); window(x, y);
            break;
        case RETURN:
            if (fn.constructor) {
                if (n->left) evaluate(n->left);
                op(1, 0);
            } else if (!n->left) op(1, 0);
            else if (n->left->form == ADDRESS_OF) { op(3, 0); arg(slot(n->left)); }
            else {
                Id mx = 0;
                if (!fn.result) x = direct_operand(n->left, BB_OP_RET, true, true, &mx);
                else x = evaluate(n->left);
                op(2, mx); arg(x);
            }
            break;
        case METHOD: case CONSTRUCT: case INDIRECT: case CALL: case SUPER_INIT:
            evaluate(n);
            break;
        case FIELD_SET: {
            Id my = 0;
            x = receiver(n->left);
            y = direct_operand(n->right, BB_OP_SET, false, true, &my);
            line(n->token);
            op(BB_OP_SET, my << 2); arg(x); arg(text(n->token->text)); arg(y);
            break;
        }
        case UPDATE: case APPEND:
            update_collection(n);
            break;
        case WRITE:
            x = evaluate(n->left);
            op(BB_OP_WRITE, 0); arg(slot(n)); arg(x);
            break;
        case REF:
            if (n->declaration) { declare(n); reset(slot(n)); }
            op(n->declaration ? BB_OP_REF : BB_OP_REBIND_REF, 0); arg(slot(n)); arg(slot(n->left));
            link_global(n);
            break;
        case ASSIGN:
            if (!n->global && !n->body) {
                Form form = n->left->form;
                if (form == CALL || form == INDIRECT || form == METHOD) {
                    if (n->declaration) { declare(n); reset(slot(n)); }
                    n->left->retain_ref = 1;
                    expression(n->left, slot(n));
                    link_global(n);
                    break;
                }
                bool atomic = form == LITERAL || form == READ || form == THIS || form == BINARY ||
                              form == UNARY || form == INDEX || form == LENGTH || form == CAST ||
                              form == MEMBER || form == CONSTRUCT || form == ARRAY || form == MAP ||
                              form == CLASS_NAME || form == FUNCTION_VALUE || form == MAKE_ERROR;
                if (atomic) {
                    Id dest = slot(n);
                    Id dest_type = n->declaration ? annotation(n->type) : fn.locals[dest].type;
                    bool safe_direct = !(dest_type && (form == LITERAL || form == READ || form == THIS ||
                                         form == FUNCTION_VALUE || form == CLASS_NAME));
                    if (safe_direct) {
                        if (n->declaration) {
                            declare(n);
                            if (n->addressed || n->immutable || n->shared || n->type) reset(dest);
                        }
                        line(n->token);
                        expression(n->left, dest);
                        link_global(n);
                        break;
                    }
                }
            }
            if (n->body && !n->global && !n->body->global && !n->declaration && !n->body->declaration &&
                slot(n) != slot(n->body) && n->left->form == READ && !n->left->global &&
                pure(n->body->left) && !fn.locals[slot(n)].type && !fn.locals[slot(n->body)].type &&
                !n->binding->addressed && !n->body->binding->addressed) {
                y = evaluate(n->body->left);
                line(n->token);
                move(slot(n), slot(n->left), 0);
                line(n->body->token);
                move(slot(n->body), y, 0);
                break;
            }
            x = evaluate(n->left);
            if (n->body) {
                y = evaluate(n->body->left);
                assignment(n->body, y);
            }
            assignment(n, x);
            break;
        default: fail(n->token->offset, "unsupported portable statement");
        }
        if (n->form == ASSIGN || n->form == REF) {
            track_local(n);
            track_local(n->body);
        }
        fn.top = saved;
    }
    if (!terminates(root)) clear_locals(scope);
    fn.active_count = scope;
}

// Conservative source-level check. Walk flat elif chains without recursion.
static bool may_finish(Node *n) {
    for (; n; n = n->next) {
        if (n->form == RETURN || n->form == PANIC || n->form == THROW) return false;
        if (n->form == IF) {
            Node *arm = n;
            while (arm && arm->form == IF) {
                if (may_finish(arm->body)) break;
                arm = arm->otherwise;
                if (!arm || arm->form != IF || arm->next) {
                    if (!may_finish(arm)) return false;
                    break;
                }
            }
        }
        if (n->form == TRY && !may_finish(n->body)) {
            Node *h = n->otherwise;
            while (h && !may_finish(h->body)) h = h->next;
            if (!h) return false;
        }
    }
    return true;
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
    fn.result = result;
    if (options.check && result && result != NONE && may_finish(root))
        diagnostic_warning(n->token->offset, "typed function may finish without returning a value");
    fn.start = code.size;
    fn.id = functions.count++;
    if (direct) {
        Node **nodes = reserve(&declarations, functions.count, sizeof *nodes, -1);
        nodes[fn.id] = n;
    }
    fn.last_location = ABSENT;
    for (Node *a = n ? n->args : NULL; a; a = a->next) fn.arity++;
    fn.receiver = flags & 1 ? fn.arity : ABSENT;
    temps(slots + (flags & 1));
    for (Node *a = n ? n->args : NULL; a; a = a->next) {
        declare(a);
        if (a->through_ref) {
            callables = true;
            fn.locals[slot(a)].flags = 2;
        }
    }
    if (flags & 1)
        fn.locals[fn.receiver] = (Local){descriptor(owner->name), 0, options.strip ? 0 : text("this")+1, 0};
    if (defaults) {
        for (Node *m = n->body; m; m = m->next) {
            if (m->form != ASSIGN) continue;
            line(m->token);
            Id saved = fn.top, value = evaluate(m->left);
            op(BB_OP_SET, 0); arg(fn.receiver); arg(text(m->token->text)); arg(value);
            fn.top = saved;
        }
    } else statements(root, NULL);
    if (main_fn) {
        if (main_fn->args) fail(main_fn->token->offset, "automatic main takes no arguments");
        line(main_fn->token);
        op(BB_OP_CALL, 0); arg(ABSENT); arg(main_fn->entry); window(0, 0);
    }
    // Every branch to the function end targets a real instruction.
    if (n) line(n->token);
    if (result && result != NONE) { op(BB_OP_PANIC, 2); arg(text("missing return value")); }
    else op(1, 0);
    const char *name = !n ? "<entry>" : defaults ? "<defaults>" : n->token->text;
    char qualified[2 * sizeof n->token->text + 9];
    if (n && n->token->module) {
        const char *path = module_path(n->token->module);
        const char *slash = strrchr(path, '/');
        snprintf(qualified, sizeof qualified, "%s%s::%s",
                 standard_module(n->token->module) ? "std." : "", slash ? slash+1 : path, name);
        name = qualified;
    }
    word(&functions, text(name));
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

// The invocation directory is the project root for single-file builds.
// Never expose directories outside it unless explicitly requested.
static void debug_file(int id) {
    const char *path = module_path(id);
    char *file = realpath(path, NULL);
    char *root = realpath(".", NULL);
    const char *name = file ? file : path;
    if (options.absolute && !file) fail(-1, "cannot resolve source path");
    if (!options.absolute) {
        size_t n = root ? strlen(root) : 0;
        if (file && n && !strncmp(file, root, n) && (n == 1 || file[n] == '/'))
            name = file + n + (n != 1);
        else {
            const char *slash = strrchr(path, '/');
            name = slash ? slash+1 : path;
        }
    }
    word(&debug, text(name));
    free(root);
    free(file);
    word(&debug, options.embed ? text(module_source(id)) : ABSENT);
}

static Section signatures, modules, externals;

static int external_order(const void *left, const void *right) {
    Node *a = *(Node *const *)left, *b = *(Node *const *)right;
    int cmp = strcmp(a->provider, b->provider);
    return cmp ? cmp : strcmp(a->token->text, b->token->text);
}

static void native_tables(Node *root) {
    static Node *exports[LIMIT];
    static Node *unique[LIMIT];
    Id count = 0;
    for (Node *n = root; n; n = n->next) if (n->provider) {
        if (count == LIMIT) fail(-1, "too many externals");
        exports[count++] = n;
    }
    if (count) callables = true;
    qsort(exports, count, sizeof *exports, external_order);
    word(&modules, 0);
    word(&signatures, 0);
    word(&externals, count);

    for (Id i = 0; i < count; i++) {
        Node *n = exports[i];
        n->entry = i;
        if (!i || strcmp(exports[i-1]->provider, n->provider)) {
            word(&modules, text(n->provider));
            word(&modules, text(n->version));
            word(&modules, n->abi_minor << 16);
            modules.count++;
        } else if (exports[i-1]->token->module != n->token->module)
            fail(-1, "conflicting module '%s'", n->provider);
        Id id = 0;
        for (; id < signatures.count; id++) {
            Node *other = unique[id];
            if (strcmp(n->type->text, other->type->text) ||
                strcmp(n->effect ? n->effect->text : "", other->effect ? other->effect->text : "")) continue;
            Node *a = n->args, *p = other->args;
            while (a && p && a->through_ref == p->through_ref &&
                   !strcmp(a->token->text, p->token->text) && !strcmp(a->type->text, p->type->text)) {
                a = a->next;
                p = p->next;
            }
            if (!a && !p) break;
        }
        if (id == signatures.count) {
            unique[signatures.count++] = n;
            Id start = signatures.size, arity = 0;
            word(&signatures, 0);
            for (Node *a = n->args; a; a = a->next) {
                word(&signatures, text(a->token->text));
                word(&signatures, descriptor(a->type->text));
                word(&signatures, a->through_ref);
                arity++;
            }
            patch(&signatures, start, arity);
            word(&signatures, descriptor(n->type->text));
            word(&signatures, n->effect ? descriptor(n->effect->text) : 0);
        }
        word(&externals, modules.count-1);
        word(&externals, text(n->token->text));
        word(&externals, id);
    }
    patch(&modules, 0, modules.count);
    patch(&signatures, 0, signatures.count);
}

static bool has_ref_parameter(Node *function) {
    for (Node *a = function->args; a; a = a->next)
        if (a->through_ref) return true;
    return false;
}

static void generate(Node *root, int slots) {
    for (int i = 0; i < 7; i++) if (sections[i] != &code) word(sections[i], 0);
    native_tables(root);
    Node *main_fn = NULL;
    int id = 1;
    for (Node *n = root; n; n = n->next) {
        if (n->form == FUNCTION && !n->provider) {
            if (has_ref_parameter(n)) callables = true;
            n->entry = id++;
            if (!n->token->module && !strcmp(n->token->text, "main")) main_fn = n;
        } else if (n->form == CLASS) {
            n->entry = id++;
            owners[classes.count++] = n->klass;
            for (Node *m = n->body; m; m = m->next) {
                if (m->form != FUNCTION) continue;
                if (has_ref_parameter(m)) callables = true;
                m->entry = id++;
            }
        }
    }
    // Freeze call lowering before emission. Incidental profile upgrades
    // such as OPEN_FILE must not affect later argument or call opcodes.
    preserve_arguments = callables || uses_function_values();
    function(NULL, root, slots, main_fn);
    for (Node *n = root; n; n = n->next) {
        if (n->form == FUNCTION && !n->provider) {
            select_module(n->token->module);
            function(n, n->body, n->slot_count, NULL);
            select_module(0);
        }
        if (n->form == CLASS) emit_class(n);
    }
    if (!options.strip) {
        int files = options.no_map ? 0 : module_count();
        word(&debug, files);
        for (int i = 0; i < files; i++) debug_file(i);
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
    Id legacy = options.strip ? 7 : 8;
    Id count = legacy + (callables ? 3 : 0);
    Section *payload[11];
    for (Id i = 0; i < legacy; i++) payload[i] = sections[i];

    if (callables) {
        payload[legacy] = &signatures;
        payload[legacy+1] = &modules;
        payload[legacy+2] = &externals;
    }
    Id offset = 32 + 24*count;
    append(&header, "BBVM", 4);
    number(&header, 0, 2); number(&header, callables ? 2 : 1, 2);
    word(&header, BB_FEATURE_RECOVERY | BB_FEATURE_CHECKS | (uses_pairs ? BB_FEATURE_PAIRS : 0)); word(&header, count); word(&header, 32); word(&header, 0);
    number(&header, 0, 8);
    for (Id i = 0; i < count; i++) {
        Id id = i < legacy ? i+1 : 9+i-legacy;
        word(&header, id); word(&header, id != 8);
        number(&header, offset, 8); number(&header, payload[i]->size, 8);
        offset += payload[i]->size;
    }
    if (offset > MAX_FILE) fail(-1, "bytecode image too large");
    patch(&header, 24, offset);
    if (!output || !strcmp(output, "-")) {
        // Run the same packed sections used for .bbc, without touching disk.
        unsigned char *bytes = malloc(offset);
        if (!bytes) fail(-1, "out of memory");
        memcpy(bytes, header.bytes.data, header.size);
        size_t pos = header.size;
        for (Id i = 0; i < count; i++) {
            Section *s = payload[i];
            memcpy(bytes+pos, s->bytes.data, s->size);
            pos += s->size;
        }
        char error[512];
        BBImage *image = bb_load_owned(bytes, offset, error, sizeof error);
        if (!image) {
            report_call_error(error);
            fail(-1, "internal: generated bytecode rejected: %s", error);
        }
        if (options.check) {
            bool valid = !options.launch.deployment ||
                load_providers(image, options.launch, source_manifest, error, sizeof error);
            if (!valid) fprintf(stderr, "deployment check failed: %s\n", error);
            bb_free(image);
            return !valid;
        }
        if (output) {
            bool written = fwrite(bytes, 1, offset, stdout) == offset && !fflush(stdout);
            bb_free(image);
            if (!written) perror("stdout");
            return !written;
        }
        BBSource context = {0};
        bool ok = load_providers(image, options.launch, source_manifest, error, sizeof error);
        select_module(0);
        if (ok) ok = bb_execute_source(image, &context, error, sizeof error);
        if (fflush(stdout) || ferror(stdout)) {
            fputs("cannot write standard output\n", stderr);
            if (ok) { bb_free(image); return 1; }
        }
        int where = 0;
        if (!ok && context.line) {
            select_module(context.file);
            const char *source = module_source(context.file), *p = source;
            while (context.line > 1 && *p) if (*p++ == '\n') context.line--;
            if (context.line == 1 && context.column <= strlen(p)+1)
                where = (int)(p-source) + (int)context.column - 1;
        }
        if (!ok && context.declaration) {
            Node *function = ((Node **)declarations.data)[context.function];
            if (function) {
                Node *at = function;
                if (context.parameter) {
                    at = function->args;
                    for (Id i = 1; at && i < context.parameter; i++) at = at->next;
                }
                // Standard library parameter errors belong at the caller.
                if (at && !(context.parameter && context.line && standard_module(at->token->module))) {
                    select_module(at->token->module);
                    where = at->token->offset;
                }
            }
        }
        if (!ok) {
            diagnostic_error(where, "%s", error);
            bb_print_trace(image);
        }
        bb_free(image);
        return !ok;
    }
    OutputFile file;
    if (!open_output(&file, path, output)) return 1;
    FILE *out = file.stream;
    bool ok = fwrite(header.bytes.data, 1, header.size, out) == header.size;
    for (Id i = 0; ok && i < count; i++) {
        Section *s = payload[i];
        ok = fwrite(s->bytes.data, 1, s->size, out) == s->size;
    }
    if (fclose(out) || !ok) { perror(output); return finish_output(&file, 0); }
    char error[256];
    BBImage *image = bb_load(file.temporary, error, sizeof error);
    if (!image) {
        finish_output(&file, 0);
        report_call_error(error);
        fprintf(stderr, "%s: bytecode verification failed: %s\n", path, error);
        return 1;
    }
    bb_free(image);
    return finish_output(&file, 1);
}

int build_image(Node *root, int slots, const char *path,
                const char *output, BuildOptions opts) {
    options = opts;
    direct = !output && !opts.check;
    generate(root, slots);
    return write_image(path, output);
}
