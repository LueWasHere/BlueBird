#pragma once
typedef enum { END, NAME, INIT, NUMBER, STRING, RANGE, ARROW, EQ, NE, LE, GE } Kind;
typedef struct {
    int kind, line, indent, offset, module, column, interpolation;
    char text[128];
    const char *literal;
} Token;
struct Buffer;
Token *lex(char *source, struct Buffer *buffer, struct Buffer *strings);
