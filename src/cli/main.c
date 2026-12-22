#include "core/storage.h"
#include "diagnostics/error.h"
#include <stdio.h>
#include <string.h>
#include "bytecode/code.h"

int main(int argc, char **argv) {
    if (argc != 2 || !strcmp(argv[1], "--help")) {
        fprintf(stderr, "Usage: bluebird FILE.bb\n");
        return argc == 2 ? 0 : 2;
    }
    FILE *file = fopen(argv[1], "rb");
    if (!file) {
        perror(argv[1]);
        return 1;
    }
    enum { CHUNK = 16 * 1024 };
    static Buffer input;
    size_t n = 0;
    char *source;
    do {
        source = reserve(&input, n + CHUNK + 1, 1, -1);
        size_t got = fread(source + n, 1, CHUNK, file);
        if (ferror(file) || memchr(source + n, 0, got)) {
            fclose(file);
            fail(-1, "expected a readable text file");
        }
        n += got;
    } while (!feof(file));
    fclose(file);
    source[n] = 0;
    diagnostic_source(argv[1], source);
    Node *root = parse(lex(source));
    int slots = resolve(root);
    run(compile(root, slots));
    return 0;
}
