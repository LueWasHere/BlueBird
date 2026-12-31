#include "compiler/modules.h"
#include "cli/listing.h"
#include "cli/sdk.h"
#include "cli/test_runner.h"
#include "compiler/portable.h"
#include "bytecode/image.h"
#include "core/storage.h"
#include "core/display.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "cli/version.h"

static bool image_file(const char *path) {
    struct stat info;
    if (stat(path, &info) || !S_ISREG(info.st_mode)) return false;
    FILE *input = fopen(path, "rb");
    if (!input) return false;
    char magic[4];
    bool image = fread(magic, 1, sizeof magic, input) == sizeof magic &&
                 !memcmp(magic, "BBVM", sizeof magic);
    fclose(input);
    return image;
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "--version")) return show_version("bluebird");
    if (argc >= 2 && !strcmp(argv[1], "sdk")) return sdk_command(argc, argv);
    if (argc >= 2 && !strcmp(argv[1], "test")) return test_command(argc, argv);
    if (argc == 3 && !strcmp(argv[2], "--help") &&
        (!strcmp(argv[1], "build") || !strcmp(argv[1], "run") ||
         !strcmp(argv[1], "check") || !strcmp(argv[1], "verify") ||
         !strcmp(argv[1], "inspect") || !strcmp(argv[1], "disasm"))) {
        argv[1] = argv[2];
        argc = 2;
    }
    if (argc >= 2 && (!strcmp(argv[1], "inspect") || !strcmp(argv[1], "disasm"))) {
        bool assembly = !strcmp(argv[1], "disasm");
        if (argc >= 3 && argv[2][0] == '-') {
            fprintf(stderr, "invalid input option: %s\n", argv[2]);
            return 2;
        }
        if (argc == 3) return list_image(argv[2], NULL, assembly);
        if (assembly && argc == 5 && !strcmp(argv[3], "-o") && *argv[4])
            return list_image(argv[2], argv[4], true);
        fprintf(stderr, "Usage: bluebird inspect FILE.bbc\n       bluebird disasm FILE.bbc [-o FILE.bba]\n");
        return 2;
    }
    const char *command = argc > 1 ? argv[1] : "";
    bool build = !strcmp(command, "build");
    BuildOptions options = {.check = !strcmp(command, "check")};
    bool trace = false, package = false;
    if (options.check) {
        int dst = 2;
        for (int i = 2; i < argc; i++) {
            if (!trace && !strcmp(argv[i], "--trace-imports")) trace = true;
            else if (!package && !strcmp(argv[i], "--package")) package = true;
            else if (!options.launch.deployment && !strcmp(argv[i], "--deployment"))
                options.launch.deployment = true;
            else argv[dst++] = argv[i];
        }
        argv[argc = dst] = NULL;
    }
    if (strcmp(command, "verify") && !launch_options(&argc, argv, &options.launch)) return 2;
    if (build && options.launch.disabled) {
        fputs("Invalid build option: --no-native\n", stderr);
        return 2;
    }
    command = argc > 1 ? argv[1] : "";
    bool verify = !strcmp(command, "verify");
    if (verify && argc != 3) {
        fputs("Usage: bluebird verify FILE.bbc\n", stderr);
        return 2;
    }
    bool explicit = build || options.check || verify || !strcmp(command, "run");
    if (*command == '-' || (explicit && argc >= 3 && argv[2][0] == '-') ||
        (build ? argc < 3 : argc != (explicit ? 3 : 2))) {
        bool help = argc == 2 && !strcmp(argv[1], "--help");
        fprintf(help ? stdout : stderr, "Usage: bluebird [--help | --version]\n       bluebird [run] [--no-native] [--module-root DIR] FILE.bb | FILE.bbc\n       bluebird sdk --help\n       bluebird test DIR [--filter TEXT] [--timeout-ms N] [--no-native]\n       bluebird check [--no-native] [--module-root DIR] [--trace-imports] [--deployment] FILE.bb | FILE.bbc\n       bluebird check --package MODULE_DIR\n"
                        "       bluebird verify FILE.bbc\n       bluebird inspect FILE.bbc\n"
                        "       bluebird disasm FILE.bbc [-o FILE.bba]\n"
                        "       bluebird build [--module-root DIR] FILE.bb [-o FILE.bbc] [--release]\n"
                        "           [--strip | --no-source-map | [--embed-source] [--absolute-paths]]\n");
        return help ? 0 : 2;
    }
    const char *path = argv[explicit ? 2 : 1], *output = NULL;
    if (verify) return bb_file(path, false, options.launch);
    const char *ext = strrchr(path, '.');
    if (build) {
        for (int i = 3; i < argc; i++) {
            if (!strcmp(argv[i], "--strip")) options.strip = true;
            else if (!strcmp(argv[i], "--no-source-map")) options.no_map = true;
            else if (!strcmp(argv[i], "--embed-source")) options.embed = true;
            else if (!strcmp(argv[i], "--absolute-paths")) options.absolute = true;
            else if (!strcmp(argv[i], "--release")) options.release = true;
            else if (!strcmp(argv[i], "-o")) {
                if (output) { fputs("duplicate -o option\n", stderr); return 2; }
                if (i+1 == argc || !*argv[i+1] || (argv[i+1][0] == '-' && strcmp(argv[i+1], "-"))) {
                    fputs("-o requires a nonempty output path (use ./ for leading dashes)\n", stderr);
                    return 2;
                }
                output = argv[++i];
            }
            else { fprintf(stderr, "Invalid build option: %s\n", argv[i]); return 2; }
        }
        if ((options.strip && options.no_map) ||
            ((options.strip || options.no_map) && (options.embed || options.absolute))) {
            fputs("Conflicting debug options\n", stderr);
            return 2;
        }
        if (!output) {
            static Buffer name;
            char *dest = reserve(&name, strlen(path)+5, 1, -1);
            sprintf(dest, "%s%s", path, ext && !strcmp(ext, ".bb") ? "c" : ".bbc");
            output = dest;
        }
    } else if (!package && ((ext && !strcmp(ext, ".bbc")) || image_file(path))) {
        if (trace) { fputs("Import tracing requires source\n", stderr); return 2; }
        return bb_file(path, !options.check, options.launch);
    }
    set_module_root(options.launch.root);
    Node *root = package ? load_package(path) : load_program(path, output);
    int slots = resolve(root);
    if (trace) {
        for (int i = 1; i < module_count(); i++) {
            const char *name = module_path(i);
            char safe[8192];
            display_fragment(safe, sizeof safe, (const unsigned char *)name, strlen(name));
            fprintf(stderr, "import %s\n", safe);
        }
    }
    return build_image(root, slots, path, output, options);
}
