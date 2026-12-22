#include "bytecode/image.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc != 2 || !strcmp(argv[1], "--help")) {
        fprintf(stderr, "Usage: bbvm FILE.bbc\n");
        return argc == 2 ? 0 : 2;
    }
    return bb_file(argv[1], true);
}
