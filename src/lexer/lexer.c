#include <ctype.h>
#include <string.h>
#include "lexer/token.h"
#include "diagnostics/error.h"

static Token tokens[8192];
static int count;

static Token *emit(int kind, int line, int indent) {
    if (count >= 8191) fail(line, "too many tokens");
    Token *t = &tokens[count++];
    *t = (Token){.kind=kind, .line=line, .indent=indent};
    return t;
}

static char *scan(char *p, int line, int indent, int depth);

// Lower interpolations to parenthesized string concatenation. The ordinary
// expression parser handles each field, including nested calls and indexing.
static char *quoted(char *p, int line, int indent, int depth, int formatted) {
    char quote = *p++;
    if (formatted) emit('(', line, indent);
    Token *part = emit(STRING, line, indent);
    size_t n = 0;
    while (*p && *p != quote && *p != '\n') {
        char c = *p++;
        if (c == '\\') {
            if (!*p) fail(line, "unfinished escape");
            c = *p++;
            if (c == 'n') c = '\n';
            else if (c == 't') c = '\t';
            else if (c == 'r') c = '\r';
            else if (c != '\\' && c != '"' && c != '\'') fail(line, "unknown escape");
        } else if (formatted && (c == '{' || c == '}')) {
            if (*p == c) p++;
            else if (c == '}') fail(line, "unmatched closing brace");
            else {
                emit('+', line, indent);
                strcpy(emit(NAME, line, indent)->text, "string");
                emit('(', line, indent);
                p = scan(p, line, indent, depth + 1);
                emit(')', line, indent);
                emit('+', line, indent);
                part = emit(STRING, line, indent);
                n = 0;
                continue;
            }
        }
        if (n + 1 >= sizeof part->text) fail(line, "token too long");
        part->text[n++] = c;
    }
    if (*p != quote) fail(line, "unterminated string");
    if (formatted) emit(')', line, indent);
    return p + 1;
}

static char *scan(char *p, int line, int indent, int depth) {
    if (depth > 32) fail(line, "interpolation too deep");
    int start = !depth, braces = 0;
    while (*p) {
        if (depth) {
            if (*p == '\n') fail(line, "unterminated interpolation");
            if (*p == '{') braces++;
            if (*p == '}') {
                if (!braces) return p + 1;
                braces--;
            }
        }
        if (*p == '\n') {
            line++;
            indent = 0;
            start = 1;
            p++;
            continue;
        }
        if (!depth && !strncmp(p, "###", 3)) {
            int opening = line;
            p += 3;
            while (*p && strncmp(p, "###", 3)) {
                if (*p++ == '\n') {
                    line++;
                    indent = 0;
                    start = 1;
                }
            }
            if (!*p) fail(opening, "unterminated block comment");
            p += 3;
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
        start = 0;
        int formatted = *p == 'f' && (p[1] == '"' || p[1] == 39);
        if (formatted || *p == '"' || *p == 39) {
            p = quoted(p + formatted, line, indent, depth, formatted);
            continue;
        }
        Token *t = emit(0, line, indent);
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
            if (!strchr(".=<>+*/%!|[]-(),:;{}@", c)) fail(line, "unexpected character");
            t->kind = c;
        }
        size_t n = p - begin;
        if (n >= sizeof t->text) fail(line, "token too long");
        memcpy(t->text, begin, n);
        if (t->kind == NAME && !strcmp(t->text, "init")) t->kind = INIT;
    }
    if (depth) fail(line, "unterminated interpolation");
    tokens[count] = (Token){.kind=END, .line=line};
    return p;
}

Token *lex(char *source) {
    count = 0;
    scan(source, 1, 0, 0);
    return tokens;
}
