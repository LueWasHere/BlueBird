#pragma once
#include "runtime/value.h"

typedef struct Method {
    const char *name;
    int entry, arity, private_member, needs_self;
    struct Method *next;
} Method;

typedef struct Field {
    const char *name;
    int index, private_member, immutable;
    Type type;
    const char *annotation;
    struct Field *next;
} Field;

typedef struct Class {
    const char *name;
    struct Class *parent;
    Method *methods, *constructor;
    Field *fields;
    int count, entry;
} Class;

int error_name(const char *name);
Class *declare_class(const char *name, int offset);
Class *find_class(const char *name);
Method *declare_method(Class *klass, const char *name, int constructor, int offset);
Field *declare_field(Class *klass, const char *name, int offset, int explicit_field);
Value instantiate(Class *klass, int offset);
Method *dispatch(Value *receiver, const char *name, Class *caller, int offset);
Value field_read(Value receiver, const char *name, Class *caller, int offset);
void field_write(Value receiver, const char *name, Class *caller, Value v, int offset);
Value copy_instance(Value value, int offset);
Type annotation_type(const char *name, int offset);
Value enforce(Type type, const char *name, Value v, int offset);
