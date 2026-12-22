#include <ctype.h>
#include <string.h>
#include "runtime/class.h"
#include "runtime/heap.h"
#include "diagnostics/error.h"

static Class classes[SLOTS];
static Method methods[SLOTS];
static Field fields[SLOTS];
static int class_count, method_count, field_count;

int error_name(const char *name) {
    size_t n = strlen(name);
    return n >= 5 && isupper((unsigned char)*name) && !strcmp(name+n-5, "Error");
}

Class *find_class(const char *name) {
    for (int i = 0; i < class_count; i++)
        if (!strcmp(classes[i].name, name)) return &classes[i];
    return NULL;
}

Class *declare_class(const char *name, int line) {
    if (class_count == SLOTS) fail(line, "too many classes");
    if (find_class(name) || type_name(name) || error_name(name))
        fail(line, "duplicate or reserved class name");
    Class *c = &classes[class_count++];
    c->name = name;
    return c;
}

Method *declare_method(Class *c, const char *name, int constructor, int line) {
    if (method_count == SLOTS) fail(line, "too many methods");
    for (Method *m = c->methods; m; m = m->next)
        if (!strcmp(m->name, name)) fail(line, "duplicate method");
    Method *m = &methods[method_count++];
    m->name = name;
    m->next = c->methods;
    c->methods = m;
    if (constructor) c->constructor = m;
    return m;
}

Field *declare_field(Class *c, const char *name, int line, int explicit_field) {
    for (Field *f = c->fields; f; f = f->next) {
        if (strcmp(f->name, name)) continue;
        if (explicit_field) fail(line, "duplicate field");
        return f;
    }
    if (field_count == SLOTS) fail(line, "too many fields");
    Field *f = &fields[field_count++];
    f->name = name;
    f->index = ++c->count;
    f->next = c->fields;
    c->fields = f;
    return f;
}

// Element zero holds the base instance. The ordinary heap tracer visits
// it and every field just as it visits list elements.
Value instantiate(Class *klass, int line) {
    Value slots[SLOTS+1] = {0};
    Value v = list_new(slots, klass->count + 1, line);
    v.type = INSTANCE;
    v.klass = klass;
    return v;
}

static Value clone(Value v, int line, int depth) {
    if (v.type != INSTANCE) return v;
    if (depth > 128) fail(line, "object nesting too deep");
    Value copy = instantiate(v.klass, line);
    for (size_t i = 0; i < v.object->length; i++)
        copy.object->items[i] = clone(v.object->items[i], line, depth + 1);
    return copy;
}

Value copy_instance(Value v, int line) {
    return clone(v, line, 0);
}

static void parent(Value *v, int line) {
    if (v->type == INSTANCE) {
        int readonly = v->readonly;
        *v = v->object->items[0];
        v->readonly |= readonly;
        if (v->type != INSTANCE) fail(line, "base not initialized");
    } else v->klass = v->klass->parent;
}

Method *dispatch(Value *v, const char *name, Class *caller, int line) {
    if (v->type != INSTANCE && v->type != CLASS_VALUE) fail(line, "expected class or instance");
    for (;;) {
        Class *c = v->klass;
        for (Method *m = c->methods; m; m = m->next) {
            if (m == c->constructor || strcmp(m->name, name)) continue;
            if (m->private_member && c != caller) fail(line, "private method");
            if (m->needs_self && v->type != INSTANCE) fail(line, "panic: instance required");
            return m;
        }
        if (!c->parent) fail(line, "unknown method");
        parent(v, line);
    }
}

static Field *field(Value *v, const char *name, Class *caller, int line) {
    if (v->type != INSTANCE) fail(line, "expected instance");
    for (;;) {
        for (Field *f = v->klass->fields; f; f = f->next) {
            if (strcmp(f->name, name)) continue;
            if (f->private_member && v->klass != caller) fail(line, "private field");
            return f;
        }
        if (!v->klass->parent) fail(line, "unknown field");
        parent(v, line);
    }
}

Value field_read(Value v, const char *name, Class *caller, int line) {
    if (v.type == ERROR_VALUE) {
        if (!strcmp(name, "message")) return string_new(v.string, "", line);
        if (!strcmp(name, "type")) return string_new(v.error_name, "", line);
        fail(line, "unknown error field");
    }
    Field *f = field(&v, name, caller, line);
    Value result = v.object->items[f->index];
    if (result.type == ANY) fail(line, "uninitialized field");
    result.readonly |= v.readonly || f->immutable;
    return result;
}

void field_write(Value v, const char *name, Class *caller, Value item, int line) {
    Field *f = field(&v, name, caller, line);
    if (v.readonly) fail(line, "immutable instance");
    Value *slot = &v.object->items[f->index];
    if (f->immutable && slot->type != ANY) fail(line, "immutable field");
    *slot = copy_instance(enforce(f->type, f->annotation, item, line), line);
}

Type annotation_type(const char *name, int line) {
    if (find_class(name)) return INSTANCE;
    if (error_name(name)) return ERROR_VALUE;
    Type type = type_name(name);
    if (!type) fail(line, "unknown type");
    return type;
}

Value enforce(Type type, const char *name, Value v, int line) {
    v = constrain(type, v, line);
    if (type == INSTANCE) {
        for (Class *c = v.klass; c; c = c->parent)
            if (!strcmp(c->name, name)) return v;
        fail(line, "class type mismatch");
    }
    if (type == ERROR_VALUE && strcmp(name, "Error") && strcmp(name, v.error_name))
        fail(line, "error type mismatch");
    return v;
}
