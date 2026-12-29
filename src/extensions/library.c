#include "extensions/private.h"
#include "extensions/library.h"
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

bool open_provider(BBImage *b, const char *path, const char *name, const char *version,
                   unsigned abi_minor, const BBSignature *contract, size_t count,
                   char *error, size_t capacity) {
    if (b->native_disabled) {
        snprintf(error, capacity, "native loading disabled");
        return false;
    }
    for (BBModule *m = b->native ? b->native->modules : NULL; m; m = m->next)
        if (!strcmp(m->name, name)) {
            snprintf(error, capacity, "conflicting providers for %s", name);
            return false;
        }
    void *handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!handle) {
        snprintf(error, capacity, "cannot open %s: %s", name, dlerror());
        return false;
    }
    bool v2 = abi_minor == BB_ABI_V2_MINOR;
    bool v3 = abi_minor == BB_ABI_V3_MINOR;
    const char *entry = v3 ? "bb_module_init_v3" : v2 ? "bb_module_init_v2" : "bb_module_init_v1";
    void *symbol = dlsym(handle, entry);
    if (!symbol) {
        snprintf(error, capacity, "%s lacks %s", name, entry);
        dlclose(handle);
        return false;
    }
    BBStatus status;
    if (v3) {
        BBInitV3 init;
        _Static_assert(sizeof init == sizeof symbol, "POSIX function pointer required");
        memcpy(&init, &symbol, sizeof init);
        status = bb_native_register_v3(b, name, version, contract, count, init);
    } else if (v2) {
        BBInitV2 init;
        _Static_assert(sizeof init == sizeof symbol, "POSIX function pointer required");
        memcpy(&init, &symbol, sizeof init);
        status = bb_native_register_v2(b, name, version, contract, count, init);
    } else {
        BBInit init;
        _Static_assert(sizeof init == sizeof symbol, "POSIX function pointer required");
        memcpy(&init, &symbol, sizeof init);
        status = bb_native_register(b, name, version, contract, count, init);
    }
    if (status == BB_OK) {
        b->native->modules->library = handle;
        return true;
    } else snprintf(error, capacity, "%s@%s: %s", name, version, bb_native_error(b));
    // A failed initializer may have registered process-lifetime callbacks.
    // Keep this reference until process exit so their code remains mapped.
    return false;
}
