#define _XOPEN_SOURCE 700
#include "core/display.h"
#include <locale.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "diagnostics/error.h"

static const char *path, *source;

void diagnostic_source(const char *filename, const char *text) {
    path = filename;
    source = text;
}

// Count display cells, not bytes. Render tabs using the lexer's four spaces.
// Replace nonprinting bytes rather than sending terminal controls to stderr.
static int render(const char *p, const char *end, int print) {
    locale_t utf = newlocale(LC_CTYPE_MASK, "C.UTF-8", (locale_t)0);
    locale_t previous = utf ? uselocale(utf) : (locale_t)0;
    mbstate_t state = {0};
    int cells = 0;
    while (p < end) {
        wchar_t wc;
        size_t bytes = mbrtowc(&wc, p, end - p, &state);
        if (bytes == (size_t)-1 || bytes == (size_t)-2 || !bytes) {
            state = (mbstate_t){0};
            bytes = 1;
            if (print) fputc('?', stderr);
            cells++;
        } else if (wc == L'\t') {
            if (print) fputs("    ", stderr);
            cells += 4;
        } else {
            int width = wcwidth(wc);
            if (width < 0) {
                if (print) fputc('?', stderr);
                cells++;
            } else {
                if (print) fwrite(p, 1, bytes, stderr);
                cells += width;
            }
        }
        p += bytes;
    }
    if (utf) {
        uselocale(previous);
        freelocale(utf);
    }
    return cells;
}

static void report(int offset, const char *level, const char *format, va_list args) {
    const char *begin = source, *end = NULL;
    int column = 1, line = 1;
    if (source && offset >= 0 && (size_t)offset <= strlen(source)) {
        const char *at = source + offset;
        for (const char *p = source; p < at; p++) {
            if (*p == '\n') {
                line++;
                begin = p + 1;
            }
        }
        end = begin + strcspn(begin, "\r\n");
        column += render(begin, at, 0);
        char safe_path[8192];
        display_fragment(safe_path, sizeof safe_path, (const unsigned char *)path, strlen(path));
        fprintf(stderr, "%s:%d:%d: ", safe_path, line, column);
    }
    fputs(level, stderr);
    char message[8192], safe[8192];
    vsnprintf(message, sizeof message, format, args);
    display_fragment(safe, sizeof safe, (const unsigned char *)message, strlen(message));
    fputs(safe, stderr);
    fputc('\n', stderr);
    if (end) {
        fprintf(stderr, "%5d | ", line);
        render(begin, end, 1);
        fprintf(stderr, "\n      | %*s^\n", column - 1, "");
    }
}

void diagnostic_error(int offset, const char *format, ...) {
    va_list args;
    va_start(args, format);
    report(offset, "error: ", format, args);
    va_end(args);
}

_Noreturn void fail(int offset, const char *format, ...) {
    va_list args;
    va_start(args, format);
    report(offset, "error: ", format, args);
    va_end(args);
    exit(1);
}

void diagnostic_warning(int offset, const char *format, ...) {
    va_list args;
    va_start(args, format);
    report(offset, "warning: ", format, args);
    va_end(args);
}
