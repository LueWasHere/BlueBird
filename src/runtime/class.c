#include <ctype.h>
#include <string.h>
#include "runtime/class.h"
#include "runtime/heap.h"
#include "diagnostics/error.h"

enum { CLASS_LIMIT = 256 };
static Class classes[CLASS_LIMIT];
static Method methods[CLASS_LIMIT];
static Field fields[CLASS_LIMIT];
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

Class *declare_class(const char *name, int offset) {
    if (class_count == CLASS_LIMIT) fail(offset, "too many classes");
    if (find_class(name) || type_name(name) || error_name(name))
        fail(offset, "duplicate or reserved class name");
    Class *c = &classes[class_count++];
    c->name = name;
    return c;
}

Method *declare_method(Class *c, const char *name, int constructor, int offset) {
    if (method_count == CLASS_LIMIT) fail(offset, "too many methods");
    for (Method *m = c->methods; m; m = m->next)
        if (!strcmp(m->name, name)) fail(offset, "duplicate method");
    Method *m = &methods[method_count++];
    m->name = name;
    m->next = c->methods;
    c->methods = m;
    if (constructor) c->constructor = m;
    return m;
}

Field *declare_field(Class *c, const char *name, int offset, int explicit_field) {
    for (Field *f = c->fields; f; f = f->next) {
        if (strcmp(f->name, name)) continue;
        if (explicit_field) fail(offset, "duplicate field");
        return f;
    }
    if (field_count == CLASS_LIMIT) fail(offset, "too many fields");
    Field *f = &fields[field_count++];
    f->name = name;
    f->index = ++c->count;
    f->next = c->fields;
    c->fields = f;
    return f;
}

// Element zero holds the base instance. The ordinary heap tracer visits
// it and every field just as it visits list elements.
Value instantiate(Class *klass, int offset) {
    Value slots[CLASS_LIMIT+1] = {0};
    Value v = list_new(slots, klass->count + 1, offset);
    v.type = INSTANCE;
    v.klass = klass;
    return v;
}

static Value clone(Value v, int offset, int depth) {
    if (v.type != INSTANCE) return v;
    if (depth > 128) fail(offset, "object nesting too deep");
    Value copy = instantiate(v.klass, offset);
    for (size_t i = 0; i < v.object->length; i++)
        copy.object->items[i] = clone(v.object->items[i], offset, depth + 1);
    return copy;
}

Value copy_instance(Value v, int offset) {
    return clone(v, offset, 0);
}

static void parent(Value *v, int offset) {
    if (v->type == INSTANCE) {
        int readonly = v->readonly;
        *v = v->object->items[0];
        v->readonly |= readonly;
        if (v->type != INSTANCE) fail(offset, "base not initialized");
    } else v->klass = v->klass->parent;
}

Method *dispatch(Value *v, const char *name, Class *caller, int offset) {
    if (v->type != INSTANCE && v->type != CLASS_VALUE) fail(offset, "expected class or instance");
    for (;;) {
        Class *c = v->klass;
        for (Method *m = c->methods; m; m = m->next) {
            if (m == c->constructor || strcmp(m->name, name)) continue;
            if (m->private_member && c != caller) fail(offset, "private method");
            if (m->needs_self && v->type != INSTANCE) fail(offset, "panic: instance required");
            return m;
        }
        if (!c->parent) fail(offset, "unknown method");
        parent(v, offset);
    }
}

static Field *field(Value *v, const char *name, Class *caller, int offset) {
    if (v->type != INSTANCE) fail(offset, "expected instance");
    for (;;) {
        for (Field *f = v->klass->fields; f; f = f->next) {
            if (strcmp(f->name, name)) continue;
            if (f->private_member && v->klass != caller) fail(offset, "private field");
            return f;
        }
        if (!v->klass->parent) fail(offset, "unknown field");
        parent(v, offset);
    }
}

Value field_read(Value v, const char *name, Class *caller, int offset) {
    if (v.type == ERROR_VALUE) {
        if (!strcmp(name, "message")) return string_new(v.string, "", offset);
        if (!strcmp(name, "type")) return string_new(v.error_name, "", offset);
        fail(offset, "unknown error field");
    }
    Field *f = field(&v, name, caller, offset);
    Value result = v.object->items[f->index];
    if (result.type == ANY) fail(offset, "uninitialized field");
    result.readonly |= v.readonly || f->immutable;
    return result;
}

void field_write(Value v, const char *name, Class *caller, Value item, int offset) {
    Field *f = field(&v, name, caller, offset);
    if (v.readonly) fail(offset, "immutable instance");
    Value *slot = &v.object->items[f->index];
    if (f->immutable && slot->type != ANY) fail(offset, "immutable field");
    *slot = copy_instance(enforce(f->type, f->annotation, item, offset), offset);
}

Type annotation_type(const char *name, int offset) {
    if (find_class(name)) return INSTANCE;
    if (error_name(name)) return ERROR_VALUE;
    Type type = type_name(name);
    if (!type) fail(offset, "unknown type");
    return type;
}

Value enforce(Type type, const char *name, Value v, int offset) {
    v = constrain(type, v, offset);
    if (type == INSTANCE) {
        for (Class *c = v.klass; c; c = c->parent)
            if (!strcmp(c->name, name)) return v;
        fail(offset, "class type mismatch");
    }
    if (type == ERROR_VALUE && strcmp(name, "Error") && strcmp(name, v.error_name))
        fail(offset, "error type mismatch");
    return v;
}
