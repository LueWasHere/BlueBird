#include "extensions/private.h"
#include "extensions/library.h"
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

bool open_provider(BBImage *b, const char *path, const char *name, const char *version,
                   const BBSignature *contract, size_t count, char *error, size_t capacity) {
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
    void *symbol = dlsym(handle, "bb_module_init_v1");
    BBInit init;
    _Static_assert(sizeof init == sizeof symbol, "POSIX function pointer required");
    memcpy(&init, &symbol, sizeof init);
    if (!init) snprintf(error, capacity, "%s lacks bb_module_init_v1", name);
    else if (bb_native_register(b, name, version, contract, count, init) == BB_OK) {
        b->native->modules->library = handle;
        return true;
    } else snprintf(error, capacity, "%s@%s: %s", name, version, bb_native_error(b));
    dlclose(handle);
    return false;
}
