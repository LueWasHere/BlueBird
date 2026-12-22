#include "cli/listing.h"
#include "compiler/portable.h"
#include "bytecode/image.h"
#include "core/storage.h"
#include "diagnostics/error.h"
#include <stdio.h>
#include <string.h>
#include "bytecode/code.h"

int main(int argc, char **argv) {
    if (argc >= 2 && (!strcmp(argv[1], "inspect") || !strcmp(argv[1], "disasm"))) {
        bool assembly = !strcmp(argv[1], "disasm");
        if (argc == 3) return list_image(argv[2], NULL, assembly);
        if (assembly && argc == 5 && !strcmp(argv[3], "-o"))
            return list_image(argv[2], argv[4], true);
        fprintf(stderr, "Usage: bluebird inspect FILE.bbc\n       bluebird disasm FILE.bbc [-o FILE.bba]\n");
        return 2;
    }
    if (argc == 3 && !strcmp(argv[1], "verify")) return bb_file(argv[2], false);
    int build = argc >= 3 && !strcmp(argv[1], "build"), strip = 0;
    const char *path = build ? argv[2] : argv[1], *output = NULL;
    if ((!build && argc != 2) || !strcmp(argv[1], "--help")) {
        fprintf(stderr, "Usage: bluebird FILE.bb | FILE.bbc\n       bluebird verify FILE.bbc\n"
                        "       bluebird inspect FILE.bbc\n       bluebird disasm FILE.bbc [-o FILE.bba]\n"
                        "       bluebird build FILE.bb [--strip] [-o FILE.bbc]\n");
        return argc == 2 && !strcmp(argv[1], "--help") ? 0 : 2;
    }
    const char *ext = strrchr(path, '.');
    if (build) {
        for (int i = 3; i < argc; i++) {
            if (!strcmp(argv[i], "--strip")) strip = 1;
            else if (!strcmp(argv[i], "-o") && i+1 < argc && !output) output = argv[++i];
            else { fprintf(stderr, "Invalid build option: %s\n", argv[i]); return 2; }
        }
        if (!output) {
            static Buffer name;
            char *dest = reserve(&name, strlen(path)+5, 1, -1);
            sprintf(dest, "%s%s", path, ext && !strcmp(ext, ".bb") ? "c" : ".bbc");
            output = dest;
        }
    } else if (ext && !strcmp(ext, ".bbc")) return bb_file(path, true);
    FILE *file = fopen(path, "rb");
    if (!file) {
        perror(path);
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
    diagnostic_source(path, source);
    Node *root = parse(lex(source));
    int slots = resolve(root);
    if (build) return build_image(root, slots, source, path, output, strip);
    run(compile(root, slots));
    return 0;
}
