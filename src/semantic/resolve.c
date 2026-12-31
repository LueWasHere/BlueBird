#include <limits.h>
#include "compiler/modules.h"
#include "core/storage.h"
#include "runtime/class.h"
#include <string.h>
#include "ast/node.h"
#include "runtime/value.h"
#include "diagnostics/error.h"

static Buffer bindings, declarations;
static Node **names;
static int depth;
static int count, next_slot, base;
static Node **functions, *current;
static int function_count, has_values;

// The image has one descriptor per slot. Only recycle plain mutable locals
// whose address never escaped and whose lexical scope has ended.
static int free_slots[4096], free_count;

static int recyclable(Node *n) {
    return n->form == ASSIGN && !n->type && !n->immutable && !n->shared &&
           !n->through_ref && !n->addressed;
}

int uses_function_values(void) { return has_values; }

static Node *find_function(Token *t) {
    for (int i = 0; i < function_count; i++)
        if (functions[i]->token->module == t->module &&
            !strcmp(functions[i]->token->text, t->text)) return functions[i];
    return imported_function(t);
}

static Node *resolve_callable(Token *name) {
    Node *fn = find_function(name);
    return fn ? fn : default_function(name);
}

static int allocate(int offset) {
    if (next_slot == INT_MAX) fail(offset, "too many variables");
    return next_slot++;
}

static Node *lookup(Token *t) {
    for (int i = count - 1; i >= base; i--)
        if (!strcmp(names[i]->token->text, t->text)) return names[i];
    return NULL;
}

static Node *global_binding(Node *n) {
    if (!current || current->token->module) return NULL;
    for (int i = base-1; i >= 0; i--) {
        if (strcmp(names[i]->token->text, n->token->text)) continue;
        n->global = 1;
        names[i]->shared = 1;
        return names[i];
    }
    return NULL;
}

static void resolve_expression(Node *n);

static void expression(Node *n) {
    // Long left-associative chains bypass the parser's parentheses depth limit.
    static int nesting;
    if (++nesting > 256) fail(n->token->offset, "expression too deep (resolver tree limit: 256)");
    resolve_expression(n);
    nesting--;
}

static void resolve_expression(Node *n) {
    const char *name = n->token->text;
    int offset = n->token->offset;
    if (n->form == READ && !strcmp(name, "this")) {
        if (!current || !current->method) fail(offset, "this outside method");
        current->method->needs_self = 1;
        n->form = THIS;
        return;
    }
    if (n->form == INDIRECT) {
        if (n->left && n->left->form == LITERAL)
            fail(offset, "a literal is not callable");
        has_values = 1;
    }
    if (n->form == METHOD && n->discard) {
        Node *receiver = n->left;
        while (receiver->form == MEMBER) receiver = receiver->left;
        if (receiver->form == INDEX)
            fail(offset, "call the method on a local copy and assign it back to the collection");
    }
    if (n->form == METHOD || n->form == MEMBER || n->form == INDIRECT) {
        expression(n->left);
        for (Node *arg = n->args; arg; arg = arg->next) expression(arg);
        return;
    }
    if (n->form == CALL && !strcmp(name, "super")) {
        if (!current || !current->klass || !n->args || n->args->form != READ)
            fail(offset, "expected super(Base) in a method");
        current->method->needs_self = 1;
        Class *base_class = find_class(n->args->token->text);
        if (!base_class || base_class == current->klass) fail(offset, "invalid base class");
        n->args = n->args->next;
        n->klass = base_class;
        if (n->discard) {
            if (!current->constructor || current->klass->parent)
                fail(offset, "super initialization requires a single constructor call");
            current->klass->parent = base_class;
            n->form = SUPER_INIT;
            for (Node *arg = n->args; arg; arg = arg->next) expression(arg);
        } else {
            if (n->args || current->klass->parent != base_class) fail(offset, "unknown base class");
            n->form = SUPER;
        }
        return;
    }
    if (n->form == CALL && error_name(name)) {
        if (n->discard || !n->args || n->args->next) fail(offset, "expected one error message");
        n->form = MAKE_ERROR;
        n->left = n->args;
        expression(n->left);
        return;
    }
    if (n->form == CALL) {
        if (type_name(n->token->text) || !strcmp(n->token->text, "len")) {
            if (!n->args || n->args->next || n->discard)
                fail(n->token->offset, "builtin requires one argument and a result");
            n->form = type_name(n->token->text) ? CAST : LENGTH;
            n->left = n->args;
            expression(n->left);
            return;
        }
        Node *binding = lookup(n->token);
        if (!binding) binding = global_binding(n);
        if (binding || (!n->token->module && find_class(name))) {
            if (binding) {
                n->form = INDIRECT;
                binding->referenced = 1;
                n->binding = binding;
                n->slot = binding->slot;
            } else {
                n->form = CONSTRUCT;
                n->klass = find_class(name);
            }
            for (Node *arg = n->args; arg; arg = arg->next) expression(arg);
            return;
        }
    }

    if (n->form == CALL) {
        if (standard_module(n->token->module) &&
            (!strcmp(name, "__dict_keys") || !strcmp(name, "__repr") || !strcmp(name, "__search_equal"))) {
            n->form = !strcmp(name, "__dict_keys") ? DICT_KEYS :
                      !strcmp(name, "__repr") ? DEBUG_REPR : SEARCH_EQ;
            n->left = n->args;
            n->right = n->left ? n->left->next : NULL;
            if (n->discard || !n->left || (n->form != SEARCH_EQ ? n->right != NULL :
                                          !n->right || n->right->next))
                fail(offset, "invalid collection intrinsic call");
            expression(n->left);
            if (n->right) expression(n->right);
            return;
        }
        if (standard_module(n->token->module) &&
            (!strcmp(name, "__read_file") || !strcmp(name, "__write_file") ||
             !strcmp(name, "__append_file") || !strcmp(name, "__open_file"))) {
            n->form = !strcmp(name, "__read_file") ? FILE_READ :
                      !strcmp(name, "__write_file") ? FILE_WRITE :
                      !strcmp(name, "__append_file") ? FILE_APPEND : FILE_OPEN;
            n->left = n->args;
            n->right = n->left ? n->left->next : NULL;
            if (n->discard || !n->left || (n->form == FILE_READ ? n->right != NULL :
                                            !n->right || n->right->next))
                fail(offset, "invalid file intrinsic call");
            expression(n->left);
            if (n->right) expression(n->right);
            return;
        }
        n->function = resolve_callable(n->token);
        if (!n->function) fail(n->token->offset, "undefined function '%s' (declare functions and classes before use)", n->token->text);
        Node *param = n->function->args;
        for (Node *arg = n->args; arg; arg = arg->next) {
            if (!param) fail(n->token->offset, "too many arguments");
            if (arg->form == ADDRESS_OF && !param->through_ref)
                fail(arg->token->offset, "inline ref requires a reference parameter");
            expression(arg);
            param = param->next;
        }
        if (param) fail(n->token->offset, "too few arguments");
        if (!n->discard && n->function->type && !strcmp(n->function->type->text, "none"))
            fail(offset, "capture of none");
    } else if (n->form == ARRAY || n->form == MAP) {
        for (Node *arg = n->args; arg; arg = arg->next) expression(arg);
    } else if (n->form == READ || n->form == ADDRESS_OF) {
        Node *binding = lookup(n->token);
        if (!binding && n->form == ADDRESS_OF && global_binding(n))
            fail(offset, "cannot reference a global from a function");
        if (!binding && n->form == READ) binding = global_binding(n);
        n->binding = binding;
        if (!binding && n->form == READ && !n->token->module && find_class(name)) {
            n->form = CLASS_NAME;
            n->klass = find_class(name);
            return;
        }
        if (!binding && n->form == READ && (n->function = find_function(n->token))) {
            has_values = 1;
            n->form = FUNCTION_VALUE;
            return;
        }
        if (!binding) fail(n->token->offset, "undefined variable '%s'", n->token->text);
        binding->referenced = 1;
        n->slot = binding->slot;
        if (n->form == ADDRESS_OF) binding->addressed = 1;
    } else if (n->form == CONDITIONAL) {
        expression(n->left);
        expression(n->right);
        expression(n->otherwise);
    } else if (n->form != LITERAL) {
        expression(n->left);
        if (n->right) expression(n->right);
    }
}

static void bind(Node *n, int local) {
    Node *old = n->global ? global_binding(n) : lookup(n->token);
    if (!current && depth == 1 && !old && find_function(n->token))
        fail(n->token->offset, "variable conflicts with function '%s'", n->token->text);
    if (n->global && !old) fail(n->token->offset, "expected an existing global in a function");
    n->binding = !local && old ? old : n;
    int offset = n->token->offset;
    if (!local && old) {
        if (n->declaration) fail(offset, "duplicate declaration");
        if (old->through_ref && n->form != WRITE)
            fail(offset, "write through reference parameter with @");
        if (old->immutable && n->form != WRITE) fail(offset, "immutable binding");
        old->referenced = 1;
        old->mutated = 1;
        n->slot = old->slot;
    } else {
        if (n->form == WRITE) fail(offset, "undefined reference");
        n->slot = free_count && recyclable(n) ? free_slots[--free_count] : allocate(offset);
        names = reserve(&bindings, (size_t)count + 1, sizeof *names, offset);
        names[count++] = n;
        n->declaration = 1;
    }
}

static void resolve_function(Node *fn) {
    int enclosing_slots = next_slot;
    free_count = 0;
    next_slot = 0;
    current = fn;
    base = count;
    for (Node *p = fn->args; p; p = p->next) {
        if (lookup(p->token)) fail(p->token->offset, "duplicate parameter");
        bind(p, 1);
        if (p->through_ref) {
            if (!type_name(p->type->text) && !find_class(p->type->text))
                fail(p->type->offset, "invalid reference parameter");
            p->addressed = 1;
        }
    }
    resolve(fn->body);
    count = base;
    base = 0;
    fn->slot_count = next_slot;
    free_count = 0;
    next_slot = enclosing_slots;
    current = NULL;
}

static void resolve_class(Node *n) {
    int offset = n->token->offset;
    if (depth != 1 || current) fail(offset, "classes must be top-level");
    if (find_function(n->token)) fail(offset, "duplicate class name");
    Class *c = n->klass = declare_class(n->token->text, offset);
    Node *init = NULL;
    for (Node *m = n->body; m; m = m->next) {
        const char *name = m->token->text;
        m->klass = c;
        if (m->form == FUNCTION) {
            m->method = declare_method(c, name, m->token->offset);
            if (m->constructor) init = m;
        } else if (m->form == ASSIGN && !m->body) {
            Field *f = declare_field(c, name, m->token->offset, 1);
            f->private_member = m->private_member;
            f->immutable = m->immutable;
            if (m->type) {
                f->annotation = m->type->text;
                validate_type(f->annotation, m->type->offset);
            }
            // Field defaults run in a fresh constructor frame.
            base = count;
            expression(m->left);
            base = 0;
        } else fail(m->token->offset, "expected class field or method");
    }
    if (init) resolve_function(init);
    for (Node *m = n->body; m; m = m->next)
        if (m->form == FUNCTION && m != init) resolve_function(m);
}

int resolve(Node *root) {
    int saved = count;
    depth++;
    for (Node *n = root; n; n = n->next) {
        int offset = n->token->offset;
        if (n->form == BREAK || n->form == CONTINUE) continue;
        if (n->form == UPDATE || n->form == APPEND) {
            Node *binding = lookup(n->token);
            if (!binding) fail(offset, "undefined variable '%s'", n->token->text);
            if (!n->through_ref && binding->immutable) fail(offset, "immutable binding");
            binding->referenced = 1;
            binding->mutated = 1;
            n->binding = binding;
            n->slot = binding->slot;
            expression(n->left);
            if (n->right) expression(n->right);
            continue;
        }
        if (n->form == CLASS) {
            resolve_class(n);
            continue;
        }
        if (n->form == FIELD_SET) {
            expression(n->left);
            expression(n->right);
            Node *object = n->left;
            int indexed = 0;
            while (object->form == MEMBER || object->form == INDEX) {
                if (object->form == INDEX) indexed = 1;
                object = object->left;
            }
            if (object->form == THIS) current->method->writes_self = 1;
            if (object->global) fail(offset, "write a local copy back with global");
            if (indexed) fail(offset, "update a local copy and assign it back to the collection");
            if (n->left->form == THIS && current->constructor) {
                Field *f = declare_field(current->klass, n->token->text, offset, 0);
                if (n->private_member) f->private_member = 1;
            } else if (n->private_member || n->exported)
                fail(offset, "field visibility requires an initializer");
            continue;
        }
        if (n->form == TRY) {
            resolve(n->body);
            for (Node *h = n->otherwise; h; h = h->next) {
                int outer = count;
                bind(h, 1);
                resolve(h->body);
                count = outer;
            }
            continue;
        }
        if (n->form == FUNCTION) {
            select_module(n->token->module);
            const char *name = n->token->text;
            if (type_name(name) || !strcmp(name, "len") || error_name(name)) fail(offset, "reserved builtin");
            if (current || depth != 1 || n->constructor)
                fail(offset, "invalid function declaration");
            functions = reserve(&declarations, (size_t)function_count + 1, sizeof *functions, offset);
            if (find_function(n->token) || (!n->token->module && find_class(name))) fail(offset, "duplicate function");
            if (!n->token->module && lookup(n->token))
                fail(offset, "function conflicts with variable '%s'", name);
            functions[function_count++] = n;
            resolve_function(n);
            select_module(0);
            continue;
        }
        if (n->form == RETURN) {
            if (!current) fail(offset, "return outside function");
            if (current->constructor && n->left) fail(offset, "init cannot return a value");
            if (current->type && n->left && n->left->form == ADDRESS_OF)
                fail(offset, "typed function cannot return a reference");
            if (n->left && n->left->form == ADDRESS_OF) current->returns_ref = 1;
            if (current->type) {
                int expects_value = strcmp(current->type->text, "none") != 0;
                if (expects_value != (n->left != NULL))
                    fail(offset, "return does not match function signature");
            }
            if (n->left) expression(n->left);
            continue;
        }
        if (n->form == CALL || n->form == INDIRECT || n->form == METHOD) {
            expression(n);
            continue;
        }
        if (n->form == PRINT) {
            for (Node *arg = n->args; arg; arg = arg->next) expression(arg);
            continue;
        }
        expression(n->left);
        if (n->form == REF && n->left->global)
            fail(offset, "cannot reference a global from a function");
        if (n->form == THROW || n->form == PANIC) continue;
        if (n->form == IF || n->form == WHILE) {
            resolve(n->body);
            // A flat elif chain is represented as nested single IF nodes.
            Node *rest = n->otherwise;
            while (rest && rest->form == IF && !rest->next) {
                expression(rest->left);
                resolve(rest->body);
                rest = rest->otherwise;
            }
            if (rest) resolve(rest);
            continue;
        }
        if (n->form == LOOP || n->form == EACH) {
            if (n->right) expression(n->right);
            int outer = count;
            depth++;
            if (n->args) {
                // Pair discards do not shadow an outer variable named "_".
                if (strcmp(n->token->text, "_")) bind(n, 1);
                if (strcmp(n->args->token->text, "_")) bind(n->args, 1);
            } else bind(n, 1);
            n->limit = allocate(n->token->offset);
            resolve(n->body);
            count = outer;
            depth--;
        } else {
            if (n->body) expression(n->body->left);
            int may_return_ref = n->form == ASSIGN && n->left &&
                (n->left->form == CALL || n->left->form == METHOD || n->left->form == INDIRECT);
            bind(n, 0);
            if (n->form == REF) {
                if (n->left && n->left->binding) n->left->binding->addressed = 1;
                n->binding->addressed = 1;
            }
            if (may_return_ref) n->binding->addressed = 1;
            if (n->body) bind(n->body, 0);
        }
    }
    if (current) {
        for (int i = saved; i < count && free_count < 4096; i++)
            if (recyclable(names[i])) free_slots[free_count++] = names[i]->slot;
    }
    count = saved;
    depth--;
    return next_slot;
}
