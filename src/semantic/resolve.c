#include <string.h>
#include "ast/node.h"
#include "runtime/value.h"
#include "diagnostics/error.h"

static Node *names[SLOTS];
static int depth;
static int count, next_slot, base;
static Node *functions[SLOTS], *current;
static int function_count;

static Node *find_function(Token *t) {
    for (int i = 0; i < function_count; i++)
        if (!strcmp(functions[i]->token->text, t->text)) return functions[i];
    return NULL;
}

static int allocate(int line) {
    if (next_slot == SLOTS) fail(line, "too many variables");
    return next_slot++;
}

static Node *lookup(Token *t) {
    for (int i = count - 1; i >= base; i--)
        if (!strcmp(names[i]->token->text, t->text)) return names[i];
    return NULL;
}

static void expression(Node *n) {
    if (n->form == CALL) {
        if (type_name(n->token->text) || !strcmp(n->token->text, "len")) {
            if (!n->args || n->args->next || n->discard)
                fail(n->token->line, "builtin requires one argument and a result");
            n->form = type_name(n->token->text) ? CAST : LENGTH;
            n->left = n->args;
            expression(n->left);
            return;
        }
        n->function = find_function(n->token);
        if (!n->function) fail(n->token->line, "undefined function");
        Node *param = n->function->args;
        for (Node *arg = n->args; arg; arg = arg->next) {
            if (!param) fail(n->token->line, "too many arguments");
            expression(arg);
            param = param->next;
        }
        if (param) fail(n->token->line, "too few arguments");
    } else if (n->form == ARRAY || n->form == MAP) {
        for (Node *arg = n->args; arg; arg = arg->next) expression(arg);
    } else if (n->form == READ || n->form == ADDRESS_OF) {
        Node *binding = lookup(n->token);
        if (!binding) fail(n->token->line, "undefined variable");
        n->slot = binding->slot;
    } else if (n->form != LITERAL) {
        expression(n->left);
        if (n->right) expression(n->right);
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
        names[count++] = n;
        n->declaration = 1;
    }
}

void resolve(Node *root) {
    int saved = count;
    depth++;
    for (Node *n = root; n; n = n->next) {
        int line = n->token->line;
        if (n->form == BREAK || n->form == CONTINUE) continue;
        if (n->form == UPDATE || n->form == APPEND) {
            Node *binding = lookup(n->token);
            if (!binding) fail(line, "undefined variable");
            n->slot = binding->slot;
            expression(n->left);
            if (n->right) expression(n->right);
            continue;
        }
        if (n->form == TRY) {
            resolve(n->body);
            int outer = count;
            depth++;
            bind(n->left, 1);
            resolve(n->otherwise);
            depth--;
            count = outer;
            continue;
        }
        if (n->form == FUNCTION) {
            if (type_name(n->token->text) || !strcmp(n->token->text, "len")) fail(line, "reserved builtin");
            if (depth != 1) fail(line, "functions must be top-level");
            if (function_count == SLOTS) fail(line, "too many functions");
            if (find_function(n->token)) fail(line, "duplicate function");
            functions[function_count++] = current = n;
            base = count;
            for (Node *p = n->args; p; p = p->next) {
                if (lookup(p->token)) fail(p->token->line, "duplicate parameter");
                bind(p, 1);
            }
            resolve(n->body);
            count = base;
            base = 0;
            current = NULL;
            continue;
        }
        if (n->form == RETURN) {
            if (!current) fail(line, "return outside function");
            if (current->type) {
                int expects_value = strcmp(current->type->text, "none") != 0;
                if (expects_value != (n->left != NULL))
                    fail(line, "return does not match function signature");
            }
            if (n->left) expression(n->left);
            continue;
        }
        if (n->form == CALL) {
            expression(n);
            continue;
        }
        if (n->form == PRINT) {
            for (Node *arg = n->args; arg; arg = arg->next) expression(arg);
            continue;
        }
        expression(n->left);
        if (n->form == THROW || n->form == PANIC) continue;
        if (n->form == IF || n->form == WHILE) {
            resolve(n->body);
            resolve(n->otherwise);
            continue;
        }
        if (n->form == LOOP || n->form == EACH) {
            if (n->right) expression(n->right);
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
            if (n->body) bind(n->body, 0);
        }
    }
    count = saved;
    depth--;
}
