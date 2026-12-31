#include <stdlib.h>
#include "runtime/class.h"
#include <string.h>
#include "ast/node.h"
#include "diagnostics/error.h"

static Token *at;
// AST edges are pointers, so existing nodes must never move during growth.
typedef struct Block {
    struct Block *previous;
    Node nodes[256];
} Block;

static Block *blocks;
static int used, depth, class_depth;

static void release_nodes(void) {
    while (blocks) {
        Block *old = blocks;
        blocks = blocks->previous;
        free(old);
    }
}

static Node *node(Form form, Token *token) {
    if ((form == ASSIGN || form == WRITE || form == ADDRESS_OF || form == FUNCTION ||
         form == CLASS || form == CATCH || form == LOOP || form == EACH) &&
        (!strcmp(token->text, "true") || !strcmp(token->text, "false")))
        fail(token->offset, "boolean literal cannot be used as a binding");
    if (!blocks || used == 256) {
        if (!blocks && atexit(release_nodes)) fail(token->offset, "cannot register cleanup");
        Block *block = malloc(sizeof *block);
        if (!block) fail(token->offset, "out of memory");
        block->previous = blocks;
        blocks = block;
        used = 0;
    }
    Node *n = &blocks->nodes[used++];
    *n = (Node){.form=form, .token=token};
    return n;
}

static int word(const char *s) {
    return at->kind == NAME && !strcmp(at->text, s);
}

static int take(int kind) {
    if (at->kind != kind) return 0;
    at++;
    return 1;
}

static Token *expect(int kind) {
    if (!take(kind)) {
        if (kind == NAME) fail(at->offset, "unexpected token: expected a name");
        if (kind == END) fail(at->offset, "unexpected token after program");
        static const char *const spelling[] = {
            [RANGE] = "..", [ARROW] = "->", [EQ] = "==", [NE] = "!=",
            [LE] = "<=", [GE] = ">="
        };
        if (kind >= RANGE && kind <= GE)
            fail(at->offset, "unexpected token: expected '%s'", spelling[kind]);
        fail(at->offset, "unexpected token: expected '%c'", kind);
    }
    return at - 1;
}

static Node *expression(void);
static Node *block(int indent, int braces);
static int nesting;

static Token *binding_type(void) {
    if (word("none")) fail(at->offset, "none is only valid as a result type");
    return expect(NAME);
}

static Node *arguments(int parameters) {
    Node *head = NULL, **tail = &head;
    expect('(');
    if (!take(')')) {
        do {
            if (parameters) {
                *tail = node(ASSIGN, expect(NAME));
                if (take(':')) {
                    if (word("ref")) { at++; (*tail)->through_ref = 1; }
                    (*tail)->type = binding_type();
                }
            } else if (word("ref") && at[1].kind == NAME) {
                at++;
                *tail = node(ADDRESS_OF, expect(NAME));
            } else *tail = expression();
            tail = &(*tail)->next;
            if (at->kind == ',' && at[1].kind == ')')
                fail(at->offset, "trailing comma in argument list");
        } while (take(','));
        expect(')');
    }
    return head;
}

static Node *atom(void) {
    Token *t = at;
    if (take('{')) {
        Node *map = node(MAP, t);
        Node **tail = &map->args;
        if (!take('}')) {
            do {
                *tail = expression();
                expect(':');
                (*tail)->next = expression();
                tail = &(*tail)->next->next;
                if (at->kind == ',' && (at[1].kind == ']' || at[1].kind == '}'))
                    fail(at->offset, "trailing comma in collection");
            } while (take(','));
            expect('}');
        }
        return map;
    }
    if (take('[')) {
        Node *list = node(ARRAY, t);
        Node **tail = &list->args;
        if (!take(']')) {
            do {
                *tail = expression();
                tail = &(*tail)->next;
                if (at->kind == ',' && (at[1].kind == ']' || at[1].kind == '}'))
                    fail(at->offset, "trailing comma in collection");
            } while (take(','));
            expect(']');
        }
        return list;
    }
    if (take('(')) {
        Node *value = expression();
        expect(')');
        return value;
    }
    if (word("true") || word("false") || t->kind == STRING || t->kind == NUMBER) {
        at++;
        return node(LITERAL, t);
    }
    if (t->kind == '.' && t[1].kind == NUMBER)
        fail(t->offset, "expected a digit before the decimal point");
    Node *n = node(READ, expect(NAME));
    if (at->kind == '(' && at->line == t->line) {
        n->form = CALL;
        n->args = arguments(0);
    }
    return n;
}

static int precedence(void) {
    if (word("or")) return 1;
    if (word("and")) return 2;
    switch (at->kind) {
    case EQ: case NE: case '<': case '>': case LE: case GE: return 3;
    case '+': case '-': return 4;
    case '*': case '/': case '%': return 5;
    default: return 0;
    }
}

static Node *parse_expr(int minimum) {
    if (++nesting > 128) fail(at->offset, "expression too deep (parser nesting limit: 128)");
    Node *value;
    if (word("not") || at->kind == '!' || at->kind == '-' || at->kind == '+') {
        int level = word("not") ? 3 : 6;
        value = node(UNARY, at++);
        value->left = parse_expr(level);
    } else value = atom();
    while ((at->kind == '[' || at->kind == '.' || at->kind == '(') &&
           at->line == at[-1].line) {
        if (at->kind == '(') {
            Node *call = node(INDIRECT, at);
            call->left = value;
            call->args = arguments(0);
            value = call;
            continue;
        }
        if (take('.')) {
            if (value->form == LITERAL && value->token->kind == NUMBER && at->kind != NAME)
                fail(at[-1].offset, "expected a digit after the decimal point");
            Node *member = node(MEMBER, expect(NAME));
            member->left = value;
            if (at->kind == '(' && at->line == at[-1].line) {
                member->form = METHOD;
                member->args = arguments(0);
            }
            value = member;
            continue;
        }
        Node *index = node(INDEX, at++);
        index->left = value;
        index->right = expression();
        expect(']');
        value = index;
    }
    while (at->line == at[-1].line && precedence() >= minimum) {
        int level = precedence();
        Form form = level == 1 ? OR : level == 2 ? AND : BINARY;
        Node *binary = node(form, at++);
        binary->left = value;
        binary->right = parse_expr(level + 1);
        value = binary;
    }
    if (minimum == 1 && word("if") && at->line == at[-1].line) {
        Node *choice = node(CONDITIONAL, at++);
        choice->right = value;
        choice->left = parse_expr(1);
        if (!word("else") || at->line != at[-1].line) {
            fail(at->offset, "expected else in conditional expression");
        }
        at++;
        choice->otherwise = parse_expr(1);
        value = choice;
    }
    nesting--;
    return value;
}

static Node *expression(void) {
    return parse_expr(1);
}

static Node *suite(Token *start) {
    if (take('{')) return block(0, 1);
    if (!at->kind || at->kind == '}' || at->line == at[-1].line || at->indent <= start->indent)
        fail(at->offset, "expected indented body");
    return block(at->indent, 0);
}

// Only a single-target assignment has an unambiguous comma here.
// Keep commas as separators in calls, collections and parallel assignments.
static void grouped_integer(void) {
    if ((at->kind == '-' || at->kind == '+') && at[1].kind == NUMBER && at[2].kind == ',') {
        Token sign = *at++;
        grouped_integer();
        *--at = sign;
        return;
    }
    if (at->kind != NUMBER || at[1].kind != ',') return;
    Token *first = at;
    size_t length = strlen(first->text);
    if (length > 3 || strspn(first->text, "0123456789") != length)
        fail(first->offset, "invalid digit group");
    while (at[1].kind == ',') {
        Token *group = at + 2;
        if (group->kind != NUMBER || group->line != first->line ||
            strlen(group->text) != 3 || strspn(group->text, "0123456789") != 3)
            fail(first->offset, "invalid digit group");
        if (length + 3 >= sizeof first->text) fail(first->offset, "integer too long");
        memcpy(first->text + length, group->text, 4);
        length += 3;
        at = group;
    }
    *at = *first;
}

static Node *statement_body(void) {
    Token *start = at;
    if (word("from") || word("import")) fail(at->offset, "imports must precede statements");
    if (at->kind == ';') fail(at->offset, "empty statement");
    if (word("class")) {
        at++;
        Node *n = node(CLASS, expect(NAME));
        int saved = class_depth;
        class_depth = depth + 1;
        n->body = suite(start);
        class_depth = saved;
        return n;
    }
    if (word("guard")) {
        Node *n = node(IF, at++);
        n->left = expression();
        if (word("else")) {
            at++;
            n->otherwise = suite(start);
        } else {
            n->body = suite(start);
        }
        return n;
    }
    if (word("panic") || word("throw")) {
        Node *n = node(word("panic") ? PANIC : THROW, start);
        at++;
        n->left = expression();
        return n;
    }
    if (word("try")) {
        Node *n = node(TRY, at++);
        n->body = suite(start);
        Node **tail = &n->otherwise;
        do {
            if (!word("catch") || (at->line != at[-1].line && at->indent != start->indent))
                fail(at->offset, "expected catch");
            Token *keyword = at++;
            Node *handler = node(CATCH, expect(NAME));
            if (take(':')) {
                handler->type = expect(NAME);
                if (!error_name(handler->type->text)) fail(handler->type->offset, "expected error type");
                for (Node *prior = n->otherwise; prior; prior = prior->next)
                    if (!strcmp(prior->type->text, handler->type->text))
                        fail(handler->type->offset, "duplicate catch for %s (first caught on line %d)",
                             handler->type->text, prior->type->line);
            }
            handler->body = suite(keyword);
            *tail = handler;
            tail = &handler->next;
            if (!handler->type || !strcmp(handler->type->text, "Error")) {
                if (word("catch") && (at->line == at[-1].line || at->indent == start->indent))
                    fail(at->offset, "unreachable catch after catch-all handler");
                break;
            }
        } while (word("catch") && (at->line == at[-1].line || at->indent == start->indent));
        return n;
    }
    if (word("fn") || at->kind == INIT) {
        int constructor = at->kind == INIT;
        at++;
        if (!constructor && at->kind == INIT)
            fail(at->offset, "declare a constructor with init alone");
        Node *n = node(FUNCTION, constructor ? start : expect(NAME));
        n->constructor = constructor;
        if (at->kind == '(') n->args = arguments(1);
        if (take(ARROW)) {
            n->type = expect(NAME);
            if (take('|')) {
                expect('!');
                if (at->kind != NAME || !error_name(at->text)) fail(at->offset, "expected error type");
                n->effect = at++;
            }
        }
        n->body = suite(start);
        return n;
    }
    if (word("return")) {
        at++;
        Node *n = node(RETURN, start);
        if (word("ref") && at->line == start->line) {
            at++;
            n->left = node(ADDRESS_OF, expect(NAME));
        } else if (at->kind && at->kind != ';' && at->kind != '}' && at->line == start->line)
            n->left = expression();
        return n;
    }
    if (word("if")) {
        Node *head = NULL, **branch = &head;
        do {
            Token *keyword = at++;
            Node *n = node(IF, keyword);
            *branch = n;
            n->left = expression();
            n->body = suite(keyword);
            branch = &n->otherwise;
            if (at->line != at[-1].line && at->indent != start->indent) break;
            if (word("else")) {
                *branch = suite(at++);
                break;
            }
        } while (word("elif"));
        return head;
    }
    if (word("print")) {
        at++;
        if (at->line != start->line) fail(at->offset, "expected '(' on the same line as print");
        Node *n = node(PRINT, start);
        n->args = arguments(0);
        return n;
    }
    if (word("break") || word("continue")) {
        Form form = word("break") ? BREAK : CONTINUE;
        return node(form, at++);
    }
    if (word("while")) {
        Node *n = node(WHILE, at++);
        n->left = expression();
        n->body = suite(start);
        return n;
    }
    if (word("append")) {
        at++;
        expect('(');
        int through_ref = take('@');
        Node *n = node(APPEND, expect(NAME));
        n->through_ref = through_ref;
        expect(',');
        n->left = expression();
        expect(')');
        return n;
    }
    if (word("for")) {
        at++;
        int wrapped = take('(');
        Node *n = node(LOOP, expect(NAME));
        if (take(':')) n->type = binding_type();
        if (take(',')) {
            Node *value = n->args = node(EACH, expect(NAME));
            if (take(':')) value->type = binding_type();
            if (strcmp(value->token->text, "_") && !strcmp(n->token->text, value->token->text))
                fail(value->token->offset, "duplicate iterator name");
            for (Node *part = n; part; part = part->args)
                if (part->type && !strcmp(part->token->text, "_"))
                    fail(part->token->offset, "discard cannot have a type annotation");
        }
        if (!word("in")) fail(at->offset, "expected in");
        at++;
        n->left = expression();
        if (n->args && at->kind == RANGE)
            fail(at->offset, "two iterators require a dictionary");
        if (take(RANGE)) n->right = expression();
        else n->form = EACH;
        if (wrapped) expect(')');
        n->body = suite(start);
        return n;
    }
    if (at->kind == '(' || (at->kind == NAME &&
        (at[1].kind == '(' || at[1].kind == '.' || at[1].kind == '['))) {
        Node *call = expression();
        if (call->form == INDEX && call->left->form == READ && take('=')) {
            Node *update = node(UPDATE, call->left->token);
            update->left = call->right;
            update->right = expression();
            return update;
        }
        if (call->form == INDEX && at->kind == '=')
            fail(start->offset, "update a local copy and assign it back to the collection");
        if (call->form == MEMBER && take('=')) {
            call->form = FIELD_SET;
            call->right = expression();
            return call;
        }
        if (call->form != CALL && call->form != INDIRECT && call->form != METHOD) fail(start->offset, "expected call");
        call->discard = 1;
        return call;
    }
    if (word("global") && at[1].kind == NAME) {
        at++;
        Node *n = node(ASSIGN, expect(NAME));
        n->global = 1;
        expect('=');
        grouped_integer();
        n->left = expression();
        return n;
    }
    int immutable = word("imut");
    int declaration = immutable || word("mut");
    if (declaration) at++;
    int write = !declaration && take('@');
    Node *n = node(write ? WRITE : ASSIGN, expect(NAME));
    if (!declaration && take('[')) {
        n->form = UPDATE;
        n->through_ref = write;
        n->left = expression();
        expect(']');
        expect('=');
        n->right = expression();
        return n;
    }
    n->immutable = immutable;
    if (!write && take(':')) n->type = binding_type();
    n->declaration = declaration || n->type;
    if (!write && !n->declaration && take(','))
        n->body = node(ASSIGN, expect(NAME));
    if (n->body && !strcmp(n->token->text, n->body->token->text))
        fail(n->body->token->offset, "duplicate assignment target");
    expect('=');
    if (!n->body) grouped_integer();
    if (!write && !n->body && word("ref")) {
        at++;
        if (n->type) fail(n->type->offset, "typed binding cannot hold a reference");
        n->form = REF;
        if (word("true") || word("false")) fail(at->offset, "cannot reference a boolean literal");
        n->left = node(READ, expect(NAME));
    } else n->left = expression();
    if (n->body) {
        expect(',');
        n->body->left = expression();
    }
    return n;
}

static Node *statement(void) {
    int priv = word("priv");
    int visible = priv || word("pub");
    if (visible) at++;
    Node *n = statement_body();
    if (visible && depth != class_depth && n->form == ASSIGN)
        fail(n->token->offset, "visibility requires a function or class member");
    if (visible && n->form != FUNCTION && n->form != ASSIGN && n->form != FIELD_SET)
        fail(n->token->offset, "invalid visibility modifier");
    n->private_member = priv;
    n->exported = visible && !priv;
    return n;
}

static Node *block(int indent, int braces) {
    if (++depth > 128) fail(at->offset, "nesting too deep");
    Node *head = NULL, **tail = &head;
    while (at->kind && at->kind != '}') {
        if (!braces && at->indent < indent) break;
        if (!braces && at->indent > indent) fail(at->offset, "unexpected indentation");
        Node *n = statement();
        *tail = n;
        tail = &n->next;
        if (!take(';') && at->kind && at->kind != '}' && at->line == at[-1].line)
            fail(at->offset, "expected newline or semicolon");
    }
    if (braces) expect('}');
    depth--;
    return head;
}

Node *parse(Token *tokens) {
    at = tokens;
    Node *root = block(0, 0);
    expect(END);
    return root;
}

Node *parse_interface(Token *tokens) {
    at = tokens;
    Node *head = NULL, **tail = &head;
    while (at->kind) {
        int line = at->line;
        if (!word("pub")) fail(at->offset, "expected public interface declaration");
        at++;
        if (!word("fn")) fail(at->offset, "expected fn");
        at++;
        Node *f = node(FUNCTION, expect(NAME));
        for (Node *p = head; p; p = p->next)
            if (!strcmp(p->token->text, f->token->text))
                fail(f->token->offset, "duplicate interface function '%s'", f->token->text);
        f->exported = 1;
        *tail = f;
        tail = &f->next;
        Node **param = &f->args;
        expect('(');
        if (!take(')')) {
            do {
                Node *a = node(ASSIGN, expect(NAME));
                for (Node *p = f->args; p; p = p->next)
                    if (!strcmp(p->token->text, a->token->text))
                        fail(a->token->offset, "duplicate parameter");
                expect(':');
                if (word("ref")) { at++; a->through_ref = 1; }
                a->type = expect(NAME);
                if (!type_name(a->type->text)) fail(a->type->offset, "invalid interface parameter");
                *param = a;
                param = &a->next;
                if (at->kind == ',' && (at[1].kind == ']' || at[1].kind == '}'))
                    fail(at->offset, "trailing comma in collection");
            } while (take(','));
            expect(')');
        }
        expect(ARROW);
        f->type = expect(NAME);
        if (!type_name(f->type->text) && strcmp(f->type->text, "none"))
            fail(f->type->offset, "invalid interface result");
        if (take('|')) {
            expect('!');
            f->effect = expect(NAME);
            if (!error_name(f->effect->text)) fail(f->effect->offset, "expected error type");
        }
        if (at[-1].line != line || (at->kind && at->line == line))
            fail(f->token->offset, "expected one declaration per line");
    }
    if (!head) fail(-1, "empty interface");
    return head;
}
