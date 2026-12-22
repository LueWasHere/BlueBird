#include "cli/loader.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    LaunchOptions options = {0};
    if (!launch_options(&argc, argv, &options)) return 2;
    if (argc != 2 || !strcmp(argv[1], "--help")) {
        fprintf(stderr, "Usage: bbvm [--no-native] [--module-root DIR] FILE.bbc\n");
        return argc == 2 ? 0 : 2;
    }
    return bb_file(argv[1], true, options);
}
