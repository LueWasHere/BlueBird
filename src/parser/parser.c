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

static Node *atom(void) {
    Token *t = at;
    if (word("true") || word("false") || t->kind == STRING || t->kind == NUMBER) {
        at++;
        return node(LITERAL, t);
    }
    return node(READ, expect(NAME));
}

static Node *expression(void) {
    Node *value = atom();
    while (at->kind == '+' || at->kind == '-') {
        Token *op = at++;
        Node *sum = node(op->kind == '+' ? ADD : SUB, op);
        sum->left = value;
        sum->right = atom();
        value = sum;
    }
    return value;
}

static Node *block(int indent, int braces);

static Node *statement(void) {
    Token *start = at;
    if (word("print")) {
        at++;
        Node *n = node(PRINT, start);
        expect('(');
        n->left = expression();
        expect(')');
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
        if (take('{')) n->body = block(0, 1);
        else {
            if (at->line == at[-1].line || at->indent <= start->indent)
                fail(at->line, "expected indented loop body");
            n->body = block(at->indent, 0);
        }
        return n;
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
