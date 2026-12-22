#include <string.h>
#include "ast/node.h"
#include "diagnostics/error.h"

static Token *at;
static Node nodes[4096];
static int used, depth;

static Node *node(Form form, Token *token) {
    if (used == 4096) fail(token->line, "too many syntax nodes");
    Node *n = &nodes[used++];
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
    if (!take(kind)) fail(at->line, "unexpected token or end of file");
    return at - 1;
}

static Node *expression(void);
static Node *block(int indent, int braces);
static int nesting;

static Node *arguments(int parameters) {
    Node *head = NULL, **tail = &head;
    expect('(');
    if (!take(')')) {
        do {
            if (parameters) {
                *tail = node(ASSIGN, expect(NAME));
                if (take(':')) (*tail)->type = expect(NAME);
            } else *tail = expression();
            tail = &(*tail)->next;
        } while (take(','));
        expect(')');
    }
    return head;
}

static Node *atom(void) {
    Token *t = at;
    if (take('(')) {
        Node *value = expression();
        expect(')');
        return value;
    }
    if (word("true") || word("false") || t->kind == STRING || t->kind == NUMBER) {
        at++;
        return node(LITERAL, t);
    }
    Node *n = node(READ, expect(NAME));
    if (at->kind == '(') {
        n->form = CALL;
        n->args = arguments(0);
    }
    return n;
}

static Node *sum(void) {
    Node *value = atom();
    while (at->kind == '+' || at->kind == '-') {
        Token *op = at++;
        Node *binary = node(op->kind == '+' ? ADD : SUB, op);
        binary->left = value;
        binary->right = atom();
        value = binary;
    }
    return value;
}

static Node *expression(void) {
    if (++nesting > 128) fail(at->line, "expression too deep");
    Node *value = sum();
    int k = at->kind;
    if (k == EQ || k == NE || k == '<' || k == '>' || k == LE || k == GE) {
        Node *comparison = node(COMPARE, at++);
        comparison->left = value;
        comparison->right = sum();
        value = comparison;
    }
    nesting--;
    return value;
}

static Node *suite(Token *start) {
    if (take('{')) return block(0, 1);
    if (!at->kind || at->kind == '}' || at->line == at[-1].line || at->indent <= start->indent)
        fail(at->line, "expected indented body");
    return block(at->indent, 0);
}

static Node *statement(void) {
    Token *start = at;
    if (word("fn")) {
        at++;
        Node *n = node(FUNCTION, expect(NAME));
        if (at->kind == '(') n->args = arguments(1);
        if (take(ARROW)) n->type = expect(NAME);
        n->body = suite(start);
        return n;
    }
    if (word("return")) {
        at++;
        Node *n = node(RETURN, start);
        if (at->kind && at->kind != ';' && at->kind != '}' && at->line == start->line)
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
        Node *n = node(PRINT, start);
        n->args = arguments(0);
        return n;
    }
    if (word("for")) {
        at++;
        Node *n = node(LOOP, expect(NAME));
        if (!word("in")) fail(at->line, "expected in");
        at++;
        n->left = expression();
        expect(RANGE);
        n->right = expression();
        n->body = suite(start);
        return n;
    }
    if (at->kind == NAME && at[1].kind == '(') {
        Node *call = atom();
        if (call->form != CALL) fail(start->line, "expected call");
        call->discard = 1;
        return call;
    }
    int immutable = word("imut");
    int declaration = immutable || word("mut");
    if (declaration) at++;
    int write = !declaration && take('@');
    Node *n = node(write ? WRITE : ASSIGN, expect(NAME));
    n->immutable = immutable;
    if (!write && take(':')) n->type = expect(NAME);
    n->declaration = declaration || n->type;
    if (!write && !n->declaration && take(','))
        n->body = node(ASSIGN, expect(NAME));
    expect('=');
    if (!write && !n->body && word("ref")) {
        at++;
        n->form = REF;
        n->left = node(READ, expect(NAME));
    } else n->left = expression();
    if (n->body) {
        expect(',');
        n->body->left = expression();
    }
    return n;
}

static Node *block(int indent, int braces) {
    if (++depth > 128) fail(at->line, "nesting too deep");
    Node *head = NULL, **tail = &head;
    while (at->kind && at->kind != '}') {
        if (!braces && at->indent < indent) break;
        if (!braces && at->indent > indent) fail(at->line, "unexpected indentation");
        Node *n = statement();
        *tail = n;
        tail = &n->next;
        if (!take(';') && at->kind && at->kind != '}' && at->line == at[-1].line)
            fail(at->line, "expected newline or semicolon");
    }
    if (braces) expect('}');
    depth--;
    return head;
}

Node *parse(Token *tokens) {
    at = tokens;
    used = 0;
    Node *root = block(0, 0);
    expect(END);
    return root;
}
