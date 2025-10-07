#ifndef LEXER_H
#define LEXER_H

#include <stdlib.h>
#include <stdbool.h>

enum TokenType {
    NAME
};

typedef struct Token {
    int tokenType;
    char* tokenRaw;
} Token;

typedef struct TokenCollection {
    Token* collectedTokens;
    size_t numberOfTokens;
} TokenCollection;

TokenCollection LexFile(char* filePath, bool verbose);

#endif