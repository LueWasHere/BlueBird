#include <string.h>
#include "ast/node.h"
#include "runtime/value.h"
#include "diagnostics/error.h"

static Node *names[SLOTS];
static int scope[SLOTS], depth;
static int count, next_slot;

static int allocate(int line) {
    if (next_slot == SLOTS) fail(line, "too many variables");
    return next_slot++;
}

static Node *lookup(Token *t) {
    for (int i = count - 1; i >= 0; i--)
        if (!strcmp(names[i]->token->text, t->text)) return names[i];
    return NULL;
}

static void expression(Node *n) {
    if (n->form == READ) {
        Node *binding = lookup(n->token);
        if (!binding) fail(n->token->line, "undefined variable");
        n->slot = binding->slot;
    } else if (n->form != LITERAL) {
        expression(n->left);
        expression(n->right);
    }
}

static void bind(Node *n, int local) {
    Node *old = lookup(n->token);
    int line = n->token->line;
    if (!local && old) {
        if (n->declaration) fail(line, "duplicate declaration");
        if (old->immutable && n->form != WRITE) fail(line, "immutable binding");
        n->slot = old->slot;
    } else {
        if (n->form == WRITE) fail(line, "undefined reference");
        n->slot = allocate(line);
        scope[n->slot] = depth;
        names[count++] = n;
        n->declaration = 1;
    }
}

void resolve(Node *root) {
    int saved = count;
    depth++;
    for (Node *n = root; n; n = n->next) {
        expression(n->left);
        if (n->form == PRINT) continue;
        if (n->form == LOOP) {
            expression(n->right);
            int outer = count;
            depth++;
            bind(n, 1);
            n->limit = allocate(n->token->line);
            resolve(n->body);
            count = outer;
            depth--;
        } else {
            if (n->body) expression(n->body->left);
            bind(n, 0);
            if (n->form == REF && scope[n->slot] < scope[n->left->slot])
                fail(n->token->line, "reference escapes block");
            if (n->body) bind(n->body, 0);
        }
    }
    count = saved;
    depth--;
}
