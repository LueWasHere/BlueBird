#define _XOPEN_SOURCE 700
#include "cli/sdk.h"
#include "cli/target.h"
#include "compiler/modules.h"
#include "diagnostics/error.h"
#include "runtime/value.h"
#include <bluebird_abi.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *constant(Token *type) {
    static const char *const names[] = {
        [BOOL]="BB_BOOL", [INT]="BB_INT64", [STR]="BB_STRING", [LIST]="BB_LIST",
        [I8]="BB_INT8", [I16]="BB_INT16", [I32]="BB_INT32",
        [U8]="BB_UINT8", [U16]="BB_UINT16", [U32]="BB_UINT32", [U64]="BB_UINT64",
        [REAL]="BB_FLOAT64", [F32]="BB_FLOAT32", [UF32]="BB_UFLOAT32",
        [UF64]="BB_UFLOAT64", [CHAR]="BB_CHAR", [DICT]="BB_DICT", [CALLABLE]="BB_CALLABLE",
        [RESOURCE_TYPE]="BB_RESOURCE", [BYTES_TYPE]="BB_BYTES"
    };
    if (!strcmp(type->text, "none")) return "BB_NONE";
    const char *name = names[type_name(type->text)];
    if (!name) fail(-1, "unsupported interface type");
    return name;
}

// link_interface places all native declarations before the BlueBird bodies.
// Names and effect strings are identifiers, versions are decimal triplets.
static void generate(Node *first) {
    puts("/* Generated from the BlueBird module interface. */\n#include <bluebird_abi.h>");
    for (Node *f = first; f && f->provider; f = f->next) {
        const char *name = f->token->text;
        printf("static BBStatus bb_impl_%s(BBContext *);\n", name);
        if (!f->args) continue;
        printf("static const BBParam bb_args_%s[] = {\n", name);
        for (Node *a = f->args; a; a = a->next)
            printf("    {\"%s\", %s, %s},\n", a->token->text, constant(a->type),
                   a->through_ref ? "BB_REF" : "BB_VALUE");
        puts("};");
    }
    puts("static const BBExport bb_exports[] = {");
    for (Node *f = first; f && f->provider; f = f->next) {
        const char *name = f->token->text;
        size_t count = 0;
        for (Node *a = f->args; a; a = a->next) count++;
        printf("    {{\"%s\", ", name);
        if (count) printf("bb_args_%s", name);
        else fputs("NULL", stdout);
        printf(", %zu, %s, \"%s\"}, bb_impl_%s},\n", count, constant(f->type),
               f->effect ? f->effect->text : "Error", name);
    }
    int v2 = first->abi_minor == 2;
    int v3 = first->abi_minor == 3;
    printf("};\nstatic inline BBStatus bb_register_exports(const %s *api, BBModule *module,\n"
           "                                          void *state, BBShutdown shutdown) {\n"
           "    if (!%s(api)) return BB_PANIC;\n",
           v3 ? "BBApiV3" : v2 ? "BBApiV2" : "BBApi",
           v3 ? "bb_compatible_v3" : v2 ? "bb_compatible_v2" : "bb_compatible");
    printf("    return api->%sdefine(module, \"%s\", \"%s\", bb_exports,\n",
           v3 ? "base.base." : v2 ? "base." : "", first->provider, first->version);
    puts("                       sizeof bb_exports / sizeof bb_exports[0], state, shutdown);\n}");
}

int sdk_command(int argc, char **argv) {
    const char *option = argc > 2 ? argv[2] : "";
    if (argc == 4 && !strcmp(option, "generate")) generate(load_sdk_module(argv[3]));
    else if (argc == 3 && !strcmp(option, "--target")) puts(TARGET);
    else if (argc == 3 && !strcmp(option, "--abi")) printf("%u.%u\n", BB_ABI_MAJOR, BB_ABI_V3_MINOR);
    else if (argc == 3 && !strcmp(option, "--cflags")) puts("-std=c17 -fPIC");
    else if (argc == 3 && !strcmp(option, "--ldflags")) puts("-shared -Wl,-z,defs");
    else if (argc == 3 && !strcmp(option, "--include-dir")) {
        char path[PATH_MAX], include[PATH_MAX];
        if (!realpath("/proc/self/exe", path)) fail(-1, "cannot find compiler");
        *strrchr(path, '/') = 0;
        if (strlen(path) + sizeof "/../include" > sizeof path ||
            !realpath(strcat(path, "/../include"), include)) fail(-1, "cannot locate SDK headers");
        puts(include);
    } else {
        fputs("Usage: bluebird sdk generate MODULE_DIR\n"
              "       bluebird sdk --target | --abi | --include-dir | --cflags | --ldflags\n", stderr);
        return argc == 3 && !strcmp(option, "--help") ? 0 : 2;
    }
    return fflush(stdout) || ferror(stdout) ? 1 : 0;
}
