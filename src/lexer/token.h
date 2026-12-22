#pragma once
typedef enum { END, NAME, INIT, NUMBER, STRING, RANGE, ARROW, EQ, NE, LE, GE } Kind;
typedef struct {
    int kind, line, indent, offset, module;
    char text[128];
    int bare_call;
} Token;
struct Buffer;
Token *lex(char *source, struct Buffer *buffer);
