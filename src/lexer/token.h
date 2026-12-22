#pragma once
typedef enum { END, NAME, NUMBER, STRING, RANGE } Kind;
typedef struct {
    int kind, line, indent;
    char text[128];
} Token;
Token *lex(char *source);
