#pragma once
#include "lexer/token.h"

typedef enum { LITERAL, CONDITIONAL, READ, BINARY, UNARY, AND, OR, CAST, ARRAY, MAP, UPDATE, APPEND, INDEX, LENGTH, DICT_KEYS, SEARCH_EQ, DEBUG_REPR, ASSIGN, PRINT, LOOP, EACH, WHILE, BREAK, CONTINUE, ADDRESS_OF, REF, WRITE,
               CLASS, THIS, CLASS_NAME, MEMBER, METHOD, FIELD_SET, SUPER, SUPER_INIT, CONSTRUCT, MAKE_ERROR, CATCH,
               FILE_READ, FILE_WRITE, FILE_APPEND, FILE_OPEN, FUNCTION, FUNCTION_VALUE, INDIRECT, CALL, RETURN, IF, TRY, THROW, PANIC } Form;
typedef struct Node Node;
struct Node {
    Form form;
    Token *token, *type, *effect;
    struct Class *klass;
    struct Method *method;
    const char *provider, *version;
    unsigned abi_minor;
    int private_member, constructor, exported;
    Node *left, *right, *body, *next, *args, *function, *otherwise;
    int slot_count;
    int entry, discard, through_ref, retain_ref;
    int global, shared, referenced, mutated, returns_ref;
    Node *binding;
    int immutable, declaration, slot, limit, addressed;
};
Node *parse(Token *tokens);
int resolve(Node *root);
int uses_function_values(void);
Node *parse_interface(Token *tokens);
