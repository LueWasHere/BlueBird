#include <ctype.h>
#include <string.h>
#include "runtime/class.h"
#include "core/storage.h"
#include "diagnostics/error.h"

// AST nodes retain pointers to these declarations. Grow in stable pages
// rather than reallocating arrays that have already handed out addresses.
enum { CLASS_LIMIT = 4096, PAGE = 64 };
static Buffer classes[CLASS_LIMIT / PAGE], methods[CLASS_LIMIT / PAGE], fields[CLASS_LIMIT / PAGE];

static void *entry(Buffer *pages, int index, size_t size, int offset) {
    unsigned char *page = reserve(&pages[index / PAGE], PAGE, size, offset);
    void *value = page + size * (index % PAGE);
    memset(value, 0, size);
    return value;
}

static int class_count, method_count, field_count;

int error_name(const char *name) {
    size_t n = strlen(name);
    return n >= 5 && isupper((unsigned char)*name) && !strcmp(name+n-5, "Error");
}

Class *find_class(const char *name) {
    for (int i = 0; i < class_count; i++)
        if (!strcmp(((Class *)classes[i/PAGE].data)[i%PAGE].name, name))
            return (Class *)classes[i/PAGE].data + i%PAGE;
    return NULL;
}

Class *declare_class(const char *name, int offset) {
    if (class_count == CLASS_LIMIT) fail(offset, "too many classes");
    if (find_class(name) || type_name(name) || error_name(name))
        fail(offset, "duplicate or reserved class name");
    Class *c = entry(classes, class_count++, sizeof(Class), offset);
    c->name = name;
    return c;
}

Method *declare_method(Class *c, const char *name, int offset) {
    if (method_count == CLASS_LIMIT) fail(offset, "too many methods");
    for (Method *m = c->methods; m; m = m->next)
        if (!strcmp(m->name, name)) fail(offset, "duplicate method");
    Method *m = entry(methods, method_count++, sizeof(Method), offset);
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
    Field *f = entry(fields, field_count++, sizeof(Field), offset);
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
