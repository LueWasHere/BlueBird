#include "core/storage.h"
#include "runtime/class.h"
#include <string.h>
#include "bytecode/code.h"
#include "diagnostics/error.h"

static Buffer instructions, parameters;
static Instruction *code;
static int pc;

static Instruction *emit(Op op, Node *n) {
    code = reserve(&instructions, (size_t)pc + 1, sizeof *code, n ? n->token->offset : -1);
    Instruction *i = &code[pc++];
    *i = (Instruction){.op=op, .offset=n ? n->token->offset : 0, .global=n ? n->global : 0, .slot=n ? n->slot : 0};
    return i;
}

static int placeholder(Op op, Node *n) {
    // Emitting the body can relocate code, so patch by index.
    int index = pc;
    emit(op, n);
    return index;
}

static void annotate(Instruction *i, Token *t) {
    if (!t) return;
    i->annotation = t->text;
    i->constraint = annotation_type(t->text, t->offset);
}

static void expr(Node *n) {
    Token *t = n->token;
    if (n->form == CONDITIONAL) {
        expr(n->left);
        int branch = placeholder(BRANCH_FALSE, n);
        expr(n->right);
        int end = placeholder(JUMP, n);
        code[branch].jump = pc;
        expr(n->otherwise);
        code[end].jump = pc;
    } else if (n->form == THIS) emit(SELF, n);
    else if (n->form == SUPER) emit(BASE_VIEW, n);
    else if (n->form == CLASS_NAME) {
        emit(PUSH, n)->value = (Value){.type=CLASS_VALUE, .klass=n->klass};
    } else if (n->form == MEMBER || n->form == MAKE_ERROR) {
        expr(n->left);
        emit(n->form == MEMBER ? FIELD_READ : ERROR_NEW, n)->name = t->text;
    } else if (n->form == METHOD || n->form == CONSTRUCT || n->form == SUPER_INIT) {
        if (n->form == METHOD) expr(n->left);
        else if (n->klass) emit(PUSH, n)->value = (Value){.type=CLASS_VALUE, .klass=n->klass};
        else emit(LOAD, n);
        int count = 0;
        for (Node *arg = n->args; arg; arg = arg->next) {
            expr(arg);
            count++;
        }
        Instruction *call = emit(n->form == METHOD ? DISPATCH : NEW_INSTANCE, n);
        call->name = t->text;
        call->other = count;
        call->discard = n->discard && n->form != SUPER_INIT;
        if (n->form == SUPER_INIT) emit(INSTALL_BASE, n);
        if (n->form == METHOD && !n->discard && !n->retain_ref) emit(READ_RESULT, n);
    } else if (n->form == CALL) {

        for (Node *arg = n->args; arg; arg = arg->next) expr(arg);
        Instruction *call = emit(INVOKE, n);
        call->jump = n->function->entry;
        call->discard = n->discard;
        if (!n->discard && !n->retain_ref) emit(READ_RESULT, n);
    } else if (n->form == ADDRESS_OF) emit(ADDRESS, n);
    else if (n->form == READ) emit(LOAD, n);
    else if (n->form == LITERAL) {
        Value *v = &emit(PUSH, n)->value;
        if (t->kind == STRING) *v = (Value){.type=STR, .string=t->text};
        else if (t->kind == NAME) *v = (Value){.type=BOOL, .number=!strcmp(t->text,"true")};
        else *v = numeric_literal(t->text, t->offset);
    } else if (n->form == CAST) {
        expr(n->left);
        emit(CONVERT, n)->constraint = type_name(t->text);
    } else if (n->form == ARRAY || n->form == MAP) {
        int count = 0;
        for (Node *item = n->args; item; item = item->next) {
            expr(item);
            count++;
        }
        emit(n->form == ARRAY ? LIST_NEW : MAP_NEW, n)->other = count;
    } else {
        expr(n->left);
        if (n->form == AND || n->form == OR) {
            int skip = placeholder(SHORT, n);
            code[skip].other = n->form == OR;
            expr(n->right);
            emit(REQUIRE_BOOL, n);
            code[skip].jump = pc;
        } else if (n->form == UNARY) emit(UNARY_OP, n)->other = t->kind;
        else if (n->form == LENGTH) emit(SIZE, n);
        else {
            expr(n->right);
            if (n->form == INDEX) emit(GET, n);
            else emit(BINARY_OP, n)->other = t->kind;
        }
    }
}

static void store(Node *n) {
    Op op = n->form == REF ? LINK : n->form == WRITE ? INDIRECT : STORE;
    Instruction *i = emit(op, n);
    i->declare = n->declaration;
    i->immutable = n->immutable;
    annotate(i, n->type);
    i->other = n->left->slot;
}

static Token *result_type;
static int handlers;
typedef struct { int breaks, continues, handlers; } Loop;
static Loop *loop;

// Forward jumps temporarily link to the previous unresolved jump.
static void patch(int head, int destination) {
    while (head >= 0) {
        int previous = code[head].jump;
        code[head].jump = destination;
        head = previous;
    }
}

static void statements(Node *root);

static void function_body(Node *fn, Node *defaults) {
    Node **params = NULL;
    int count = 0;
    if (fn) {
        fn->entry = pc;
        if (fn->method) fn->method->entry = pc;
        for (Node *p = fn->args; p; p = p->next) {
            params = reserve(&parameters, (size_t)count + 1, sizeof *params, p->token->offset);
            params[count++] = p;
        }
    }
    emit(FRAME, fn)->other = fn ? fn->slot_count : 0;
    if (fn && fn->effect) emit(DECLARE_EFFECT, fn)->name = fn->effect->text;
    while (count) {
        Node *p = params[--count];
        Instruction *param = emit(STORE, p);
        param->declare = 1;
        annotate(param, p->type);
    }
    for (Node *field = defaults; field; field = field->next) {
        if (field->form != ASSIGN) continue;
        emit(SELF, field);
        expr(field->left);
        emit(FIELD_WRITE, field)->name = field->token->text;
    }
    result_type = !fn || (fn->type && !strcmp(fn->type->text, "none")) ? NULL : fn->type;
    if (fn) statements(fn->body);
    annotate(emit(RET, fn), result_type);
}

static void statements(Node *root) {

    for (Node *n = root; n; n = n->next) {
        if (n->form == BREAK || n->form == CONTINUE) {
            if (!loop) fail(n->token->offset, "outside loop");
            for (int j = loop->handlers; j < handlers; j++) emit(POP_HANDLER, n);
            int *head = n->form == BREAK ? &loop->breaks : &loop->continues;
            emit(JUMP, n)->jump = *head;
            *head = pc - 1;
            continue;
        }
        if (n->form == UPDATE || n->form == APPEND) {
            expr(n->left);
            if (n->right) expr(n->right);
            emit(n->form == UPDATE ? SET_ITEM : EXTEND, n)->through_ref = n->through_ref;
            continue;
        }
        if (n->form == FIELD_SET) {
            expr(n->left);
            expr(n->right);
            emit(FIELD_WRITE, n)->name = n->token->text;
            continue;
        }
        if (n->form == TRY) {
            int handler = placeholder(HANDLER, n);
            handlers++;
            statements(n->body);
            handlers--;
            emit(POP_HANDLER, n);
            int ends = pc;
            emit(JUMP, n)->jump = -1;
            code[handler].jump = pc;
            for (Node *h = n->otherwise; h; h = h->next) {
                int test = placeholder(MATCH_ERROR, h);
                code[test].name = h->type ? h->type->text : NULL;
                statements(h->body);
                emit(JUMP, h)->jump = ends;
                ends = pc - 1;
                code[test].jump = pc;
            }
            emit(PROPAGATE, n);
            patch(ends, pc);
            continue;
        }
        if (n->form == THROW || n->form == PANIC) {
            expr(n->left);
            emit(n->form == THROW ? RAISE : ABORT_VM, n);
            continue;
        }
        if (n->form == CLASS || n->form == FUNCTION) {
            int skip = placeholder(JUMP, n);
            if (n->form == FUNCTION) function_body(n, NULL);
            else {
                Node *init = NULL;
                for (Node *m = n->body; m; m = m->next)
                    if (m->constructor) init = m;
                n->klass->entry = pc;
                function_body(init, n->body);
                for (Node *m = n->body; m; m = m->next)
                    if (m->form == FUNCTION && m != init) function_body(m, NULL);
            }
            code[skip].jump = pc;
            continue;
        }
        if (n->form == RETURN) {
            if (n->left) expr(n->left);
            Instruction *ret = emit(RET, n);
            ret->has_value = n->left != NULL;
            annotate(ret, result_type);
            continue;
        }
        if (n->form == CALL || n->form == METHOD || n->form == SUPER_INIT || n->form == CONSTRUCT) {
            expr(n);
            continue;
        }
        if (n->form == IF) {
            Node *arm = n;
            int exits = -1;
            do {
                expr(arm->left);
                int branch = placeholder(BRANCH_FALSE, arm);
                statements(arm->body);
                emit(JUMP, arm)->jump = exits;
                exits = pc - 1;
                code[branch].jump = pc;
                arm = arm->otherwise;
            } while (arm && arm->form == IF && !arm->next);
            statements(arm);
            patch(exits, pc);
            continue;
        }
        if (n->form == PRINT) {
            int count = 0;
            for (Node *arg = n->args; arg; arg = arg->next) {
                expr(arg);
                count++;
            }
            emit(OUTPUT, n)->other = count;
            continue;
        }
        if (n->form == LOOP || n->form == EACH || n->form == WHILE) {
            Loop *outer = loop;
            Loop current = {-1, -1, handlers};
            loop = &current;
            int begin = pc;
            int test;
            expr(n->left);
            if (n->form == WHILE) test = placeholder(BRANCH_FALSE, n);
            else {
                if (n->form == LOOP) {
                    store(n);
                    expr(n->right);
                }
                Instruction *limit = emit(STORE, n);
                limit->slot = n->limit;
                limit->declare = 1;
                begin = pc;
                test = placeholder(n->form == LOOP ? TEST : ITERATE, n);
                code[test].other = n->limit;
                if (n->form == EACH) annotate(&code[test], n->type);
            }
            statements(n->body);
            patch(current.continues, pc);
            emit(n->form == LOOP ? NEXT : JUMP, n)->jump = begin;
            code[test].jump = pc;
            patch(current.breaks, pc);
            loop = outer;
            continue;
        }
        // Only direct assignments can retain returned references.
        if (n->form == ASSIGN && (n->left->form == CALL || n->left->form == METHOD)) n->left->retain_ref = 1;
        if (n->form != REF) expr(n->left);
        if (n->body) {
            if (n->body->left->form == CALL) n->body->left->retain_ref = 1;
            expr(n->body->left);
            store(n->body);
        }
        store(n);
    }
}

Instruction *compile(Node *root, int slots) {
    pc = 0;
    emit(FRAME, NULL)->other = slots;
    statements(root);
    for (Node *n = root; n; n = n->next) {
        if (n->form != FUNCTION || strcmp(n->token->text, "main")) continue;
        if (n->args) fail(n->token->offset, "automatic main takes no arguments");
        Instruction *call = emit(INVOKE, n);
        call->jump = n->entry;
        call->discard = 1;
    }
    emit(STOP, NULL);
    return code;
}
