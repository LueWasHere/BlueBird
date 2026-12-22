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
    static char source[65537];
    size_t n = fread(source, 1, sizeof source, file);
    int invalid = ferror(file) || n == sizeof source || memchr(source, 0, n);
    fclose(file);
    if (invalid) {
        fprintf(stderr, "Expected a readable text file up to 64 KiB\n");
        return 1;
    }
    diagnostic_source(argv[1], source);
    Node *root = parse(lex(source));
    resolve(root);
    run(compile(root));
    return 0;
}
