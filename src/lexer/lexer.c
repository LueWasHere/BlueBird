#include <stdbool.h>
#include "core/storage.h"
#include <string.h>
#include "lexer/token.h"
#include "diagnostics/error.h"

static bool letter(unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static bool digit(unsigned char c) {
    return c >= '0' && c <= '9';
}

static Buffer *storage;
static Token *tokens;
static int count;
static const char *source;

static Token *emit(int kind, int line, int indent, const char *at) {
    tokens = reserve(storage, (size_t)count + 2, sizeof *tokens, at - source);
    Token *t = &tokens[count++];
    *t = (Token){.kind=kind, .line=line, .indent=indent, .offset=at - source};
    return t;
}

static char *scan(char *p, int line, int indent, int depth);

// Lower interpolations to parenthesized string concatenation. The ordinary
// expression parser handles each field, including nested calls and indexing.
static char *quoted(char *p, int line, int indent, int depth, int formatted) {
    const char *opening = p - formatted;
    char quote = *p++;
    if (formatted) emit('(', line, indent, opening);
    Token *part = emit(STRING, line, indent, opening);
    size_t n = 0;
    while (*p && *p != quote && *p != '\n') {
        char c = *p++;
        if (c == '\\') {
            if (!*p) fail(p - source - 1, "unfinished escape");
            c = *p++;
            if (c == 'n') c = '\n';
            else if (c == 't') c = '\t';
            else if (c == 'r') c = '\r';
            else if (c != '\\' && c != '"' && c != '\'') fail(p - source - 2, "unknown escape");
        } else if (formatted && (c == '{' || c == '}')) {
            if (*p == c) p++;
            else if (c == '}') fail(p - source - 1, "unmatched closing brace");
            else {
                emit('+', line, indent, p - 1);
                strcpy(emit(NAME, line, indent, p - 1)->text, "string");
                emit('(', line, indent, p - 1);
                p = scan(p, line, indent, depth + 1);
                emit(')', line, indent, p - 1);
                emit('+', line, indent, p - 1);
                part = emit(STRING, line, indent, p);
                n = 0;
                continue;
            }
        }
        if (n + 1 >= sizeof part->text) fail(p - source - 1, "token too long");
        part->text[n++] = c;
    }
    if (*p != quote) fail(opening - source, "unterminated string");
    if (formatted) emit(')', line, indent, p - 1);
    return p + 1;
}

static char *scan(char *p, int line, int indent, int depth) {
    if (depth > 32) fail(p - source, "interpolation too deep");
    int start = !depth, braces = 0;
    while (*p) {
        if (depth) {
            if (*p == '\n') fail(p - source, "unterminated interpolation");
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
            int opening = p - source;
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
        if ((*p >= '\t' && *p <= '\r') || *p == ' ') {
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
        Token *t = emit(0, line, indent, p);
        char *begin = p;
        unsigned char c = *p++;
        if (letter(c) || c == '_') {
            t->kind = NAME;
            while (letter(*p) || digit(*p) || *p == '_') p++;
        } else if (digit(c)) {
            t->kind = NUMBER;
            while (digit(*p)) p++;
            if (*p == '.' && digit(p[1])) {
                p++;
                while (digit(*p)) p++;
            }
            if (*p == 'e' || *p == 'E') {
                p++;
                if (*p == '+' || *p == '-') p++;
                while (digit(*p)) p++;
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
            if (!strchr(".=<>+*/%!|[]-(),:;{}@", c)) fail(p - source - 1, "unexpected character");
            t->kind = c;
        }
        size_t n = p - begin;
        if (n >= sizeof t->text) fail(t->offset, "token too long");
        memcpy(t->text, begin, n);
        if (t->kind == NAME && !strcmp(t->text, "init")) t->kind = INIT;
    }
    if (depth) fail(p - source, "unterminated interpolation");
    // Point incomplete input at the last line of source, even with a final newline.
    const char *end = p;
    if (end > source && end[-1] == '\n') end--;
    if (end > source && end[-1] == '\r') end--;
    tokens = reserve(storage, (size_t)count + 1, sizeof *tokens, end - source);
    tokens[count] = (Token){.kind=END, .line=line, .offset=end - source};
    return p;
}

Token *lex(char *text, Buffer *buffer) {
    storage = buffer;
    source = text;
    count = 0;
    if (!strncmp(text, "\xef\xbb\xbf", 3)) text += 3;
    scan(text, 1, 0, 0);
    return tokens;
}
