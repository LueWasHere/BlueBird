#include <ctype.h>
#include <string.h>
#include "runtime/class.h"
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

Method *declare_method(Class *c, const char *name, int offset) {
    if (method_count == CLASS_LIMIT) fail(offset, "too many methods");
    for (Method *m = c->methods; m; m = m->next)
        if (!strcmp(m->name, name)) fail(offset, "duplicate method");
    Method *m = &methods[method_count++];
    m->name = name;
    m->next = c->methods;
    c->methods = m;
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
    c->count++;
    f->next = c->fields;
    c->fields = f;
    return f;
}

void validate_type(const char *name, int offset) {
    if (!find_class(name) && !error_name(name) && !type_name(name))
        fail(offset, "unknown type");
}
