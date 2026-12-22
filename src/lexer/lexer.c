#include <ctype.h>
#include <string.h>
#include "lexer/token.h"
#include "diagnostics/error.h"

Token *lex(char *p) {
    static Token tokens[8192];
    int count = 0, line = 1, indent = 0, start = 1;
    while (*p) {
        if (*p == '\n') {
            line++;
            indent = 0;
            start = 1;
            p++;
            continue;
        }
        if (*p == '#') {
            while (*p && *p != '\n') p++;
            continue;
        }
        if (isspace((unsigned char)*p)) {
            if (start) indent += *p == '\t' ? 4 : 1;
            p++;
            continue;
        }
        if (count >= 8191) fail(line, "too many tokens");
        Token *t = &tokens[count++];
        *t = (Token){.line=line, .indent=indent};
        start = 0;
        char *begin = p;
        unsigned char c = *p++;
        if (isalpha(c) || c == '_') {
            t->kind = NAME;
            while (isalnum((unsigned char)*p) || *p == '_') p++;
        } else if (isdigit(c)) {
            t->kind = NUMBER;
            while (isdigit((unsigned char)*p)) p++;
            if (*p == '.' && isdigit((unsigned char)p[1])) {
                p++;
                while (isdigit((unsigned char)*p)) p++;
            }
            if (*p == 'e' || *p == 'E') {
                p++;
                if (*p == '+' || *p == '-') p++;
                while (isdigit((unsigned char)*p)) p++;
            }
        } else if (c == '"' || c == 39) {
            t->kind = STRING;
            begin++;
            while (*p && *p != c && *p != '\n') p++;
            if (*p != c) fail(line, "unterminated string");
        } else if (c == '-' && *p == '>') {
            t->kind = ARROW;
            p++;
        } else if (*p == '=' && strchr("=!<>", c)) {
            t->kind = c == '=' ? EQ : c == '!' ? NE : c == '<' ? LE : GE;
            p++;
        } else if (c == '.' && *p == '.') {
            t->kind = RANGE;
            p++;
        } else {
            if (!strchr("=<>+*/%!|[]-(),:;{}@", c)) fail(line, "unexpected character");
            t->kind = c;
        }
        size_t n = p - begin;
        if (n >= sizeof t->text) fail(line, "token too long");
        memcpy(t->text, begin, n);
        if (t->kind == STRING) p++;
    }
    tokens[count] = (Token){.kind=END, .line=line};
    return tokens;
}
