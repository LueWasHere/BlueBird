#include "cli/loader.h"
#include <stdio.h>
#include <string.h>
#include "cli/version.h"

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "--version")) return show_version("bbvm");
    LaunchOptions options = {0};
    if (!launch_options(&argc, argv, &options)) return 2;
    if (argc != 2 || argv[1][0] == '-') {
        bool help = argc == 2 && !strcmp(argv[1], "--help");
        fprintf(help ? stdout : stderr, "Usage: bbvm [--help | --version]\n       bbvm [--no-native] [--module-root DIR] FILE.bbc\n");
        return help ? 0 : 2;
    }
    return bb_file(argv[1], true, options);
}
