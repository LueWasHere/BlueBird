#include "compiler/modules.h"
#include "cli/listing.h"
#include "cli/sdk.h"
#include "cli/test_runner.h"
#include "compiler/portable.h"
#include "bytecode/image.h"
#include "core/storage.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc >= 2 && !strcmp(argv[1], "sdk")) return sdk_command(argc, argv);
    if (argc >= 2 && !strcmp(argv[1], "test")) return test_command(argc, argv);
    if (argc >= 2 && (!strcmp(argv[1], "inspect") || !strcmp(argv[1], "disasm"))) {
        bool assembly = !strcmp(argv[1], "disasm");
        if (argc == 3) return list_image(argv[2], NULL, assembly);
        if (assembly && argc == 5 && !strcmp(argv[3], "-o"))
            return list_image(argv[2], argv[4], true);
        fprintf(stderr, "Usage: bluebird inspect FILE.bbc\n       bluebird disasm FILE.bbc [-o FILE.bba]\n");
        return 2;
    }
    if (argc == 3 && !strcmp(argv[1], "verify")) return bb_file(argv[2], false, (LaunchOptions){0});
    const char *command = argc > 1 ? argv[1] : "";
    bool build = !strcmp(command, "build");
    BuildOptions options = {.check = !strcmp(command, "check")};
    if (!build && !options.check && !launch_options(&argc, argv, &options.launch)) return 2;
    command = argc > 1 ? argv[1] : "";
    bool explicit = build || options.check || !strcmp(command, "run");
    if (!strcmp(command, "--help") || (build ? argc < 3 : argc != (explicit ? 3 : 2))) {
        fprintf(stderr, "Usage: bluebird [run] [--no-native] [--module-root DIR] FILE.bb | FILE.bbc\n       bluebird sdk --help\n       bluebird test DIR [--filter TEXT] [--timeout-ms N] [--no-native]\n       bluebird check FILE.bb\n"
                        "       bluebird verify FILE.bbc\n       bluebird inspect FILE.bbc\n"
                        "       bluebird disasm FILE.bbc [-o FILE.bba]\n"
                        "       bluebird build FILE.bb [-o FILE.bbc] [--release]\n"
                        "           [--strip | --no-source-map | [--embed-source] [--absolute-paths]]\n");
        return argc == 2 && !strcmp(argv[1], "--help") ? 0 : 2;
    }
    const char *path = argv[explicit ? 2 : 1], *output = NULL;
    const char *ext = strrchr(path, '.');
    if (build) {
        for (int i = 3; i < argc; i++) {
            if (!strcmp(argv[i], "--strip")) options.strip = true;
            else if (!strcmp(argv[i], "--no-source-map")) options.no_map = true;
            else if (!strcmp(argv[i], "--embed-source")) options.embed = true;
            else if (!strcmp(argv[i], "--absolute-paths")) options.absolute = true;
            else if (!strcmp(argv[i], "--release")) options.release = true;
            else if (!strcmp(argv[i], "-o") && i+1 < argc && !output) output = argv[++i];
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
    } else if (ext && !strcmp(ext, ".bbc")) return bb_file(path, !options.check, options.launch);
    if (options.launch.root) {
        fputs("--module-root applies only to saved images\n", stderr);
        return 2;
    }
    Node *root = load_program(path, output);
    int slots = resolve(root);
    return build_image(root, slots, path, output, options);
}
