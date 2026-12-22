#pragma once
#include "lexer/token.h"

typedef enum { LITERAL, READ, BINARY, UNARY, AND, OR, CAST, ARRAY, INDEX, LENGTH, ASSIGN, PRINT, LOOP, REF, WRITE,
               FUNCTION, CALL, RETURN, IF, TRY, THROW, PANIC } Form;
typedef struct Node Node;
struct Node {
    Form form;
    Token *token, *type;
    Node *left, *right, *body, *next, *args, *function, *otherwise;
    int entry, discard;
    int immutable, declaration, slot, limit;
};
Node *parse(Token *tokens);
void resolve(Node *root);
