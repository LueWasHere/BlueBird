#pragma once
typedef enum { END, NAME, INIT, NUMBER, STRING, RANGE, ARROW, EQ, NE, LE, GE } Kind;
typedef struct {
    int kind, line, indent;
    char text[128];
} Token;
Token *lex(char *source);
