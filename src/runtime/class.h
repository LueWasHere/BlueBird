#pragma once
#include "runtime/value.h"

typedef struct Method {
    const char *name;
    int needs_self, writes_self;
    struct Method *next;
} Method;

typedef struct Field {
    const char *name;
    int private_member, immutable;
    const char *annotation;
    struct Field *next;
} Field;

typedef struct Class {
    const char *name;
    struct Class *parent;
    Method *methods;
    Field *fields;
    int count;
} Class;

int error_name(const char *name);
Class *declare_class(const char *name, int offset);
Class *find_class(const char *name);
Method *declare_method(Class *klass, const char *name, int offset);
Field *declare_field(Class *klass, const char *name, int offset, int explicit_field);
void validate_type(const char *name, int offset);
