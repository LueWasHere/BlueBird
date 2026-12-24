# Running C extensions

## Testing a static C extension

The [public header](../../include/bluebird.h) defines experimental ABIs 0.1 through 0.3.
The [test provider](../../tests/extensions/provider.c) builds with only that
header and system headers. The [host test](../../tests/unit/extensions.c)
links it directly and supplies the expected module contract.

Run these commands from the repository root.

```sh
make build/extensions-test
build/extensions-test
```

The test exits silently on success. It also runs under `make test`.
The build compiles [a small program](../../tests/extensions/errors.bb) to
exercise error lookup against a real bytecode image.

## Provider lifecycle

1. Check `bb_compatible(api)` before using the table. Call `define` once
   during initialization. The host compares exports by name, including
   parameter names, types, reference modes, result and error effect.
   The first definition on a valid builder transfers state cleanup to the
   host, even when validation fails. A second definition invalidates the
   registration and leaves the second state with the provider.
2. Use the context only on the invoking thread and only during that call.
   Local handles keep values alive through explicit collection. Treat string
   views as borrowed bytes with an explicit length. Copy them before returning
   if needed later. Use `retain` and `borrow` for values needed by later calls
   on the same image. Release persistent handles when finished.
3. Check every status. Return the status from `result` for a value or
   `finish` for a procedure. Use `raise` for a declared error and `panic` for
   an unrecoverable failure. Clean up C resources before returning. A failed
   VM operation returns control to the provider so it can perform cleanup.
4. The host shuts down modules in reverse registration order. Shutdown hooks
   receive module state only. The runtime drops remaining roots at teardown.

## Testing bytecode linkage

Run these commands from the repository root to exercise actual imports.

```sh
make all build/linkage-test
make test-selfhosted SELFTEST_FILTER=linkage
```

The [linkage suite](../../tests/selftest/test_linkage.bb) creates temporary modules,
builds portable images and checks the reader with independent bytecode vectors.
The [static host](../../tests/unit/linkage.c) registers a C function before
calling `bb_execute`. It exercises direct calls, function values, reference
writes, forced collection and catchable errors. The VM checks every dependency
before the entry point runs, including exports that the program never calls.

The compiler accepts Linux x86-64 and ARM64 target declarations without
opening shared libraries. `bluebird verify` checks images without providers.

## Running a shared library

Only run trusted native code. A shared library can execute constructors when
opened, before its registration function runs. Its code and dependencies run
with the permissions of the host process. The OS handles transitive shared
library dependencies. BlueBird does not sandbox them.

For the [vector project](README.md#a-mixed-module), place the Linux shared
library at the path declared for the machine that runs the program. Export
`bb_module_init_v1` with C linkage and register every native function in the
manifest. Source execution uses the module directories resolved during
compilation. A saved image needs an explicit trusted root containing the
module directories, including each manifest, interface and target library.

```sh
build/bluebird project/main.bb
build/bluebird build project/main.bb -o app.bbc
build/bluebird --module-root project app.bbc
build/bbvm --module-root project app.bbc
```

Both launchers verify the image and check every module's identity, version,
ABI, function list, interface signatures, resolved paths and ELF target
before opening the first library. The loader opens each provider with
`RTLD_NOW | RTLD_LOCAL`. Registration checks the actual exports before
the first program instruction. Shutdown hooks run in reverse registration
order before libraries close.

Use `--no-native` to reject native dependencies before initialization.
Pure BlueBird programs and built-in file operations remain available.

```sh
build/bluebird --no-native project/main.bb
build/bbvm --no-native app.bbc
```

The [dynamic fixture](../../tests/extensions/dynamic.c) uses the public
header and records lifecycle events. Run the tests from the repository root.

```sh
make all build/linkage-test build/sample.so build/missing.so
make test-selfhosted SELFTEST_FILTER=dynamic
```

The tests use temporary directories and exercise both launchers.

## Calling BlueBird from C

A provider receives a callable through an ordinary parameter. For example,
this interface lets C apply a BlueBird function to one integer.

```bluebird
pub fn apply(operation: callable, x: int32) -> int32
```

The provider stores the checked API table during initialization. Its
implementation can pass argument handles straight back to the VM.

```c
static const BBApi *api;

static BBStatus apply(BBContext *ctx) {
    BBHandle operation, x, result;
    if (api->arg(ctx, 0, &operation) || api->arg(ctx, 1, &x))
        return BB_PANIC;
    BBStatus status = api->call(ctx, operation, &x, 1, &result);
    if (status != BB_OK) return status;
    return api->result(ctx, result);
}
```

The same source can call this provider or a matching BlueBird implementation.

```bluebird
from sample import apply

fn twice(x: int32) -> int32
    return x + x

print(apply(twice, 21))
```

The example prints `42`. The [callback fixture](../../tests/extensions/callbacks.c) also retains
a callable and a reference across invocations, then calls the function
twice after the original BlueBird frame has returned. Run the
[callback tests](../../tests/selftest/test_callbacks.bb) with forced collection.

```sh
make all build/sample.so build/callbacks.so
make test-selfhosted SELFTEST_FILTER=callbacks
```

See the [callback contract](abi.md#synchronous-callbacks) for cleanup,
argument ownership, return values and nesting limits.

## Native resource lifetime

A provider using [ABI 0.2 or later](sdk.md#provider-owned-resources) can return a
`resource` through a declared interface. The loader compares each module's
ABI in the image and manifest before opening libraries. It selects the matching
entry point `bb_module_init_v1`, `bb_module_init_v2`, or `bb_module_init_v3`.

- Adoption transfers ownership only after a local root exists. On failure
  the caller still owns the payload.
- All copies share a closed state. Only the originating provider can borrow
  or close a value of the expected kind. Borrowing a closed resource returns
  a null payload so the provider can choose a domain-specific error.
- A successful borrow pins the payload for the rest of that native call.
  If a nested callback closes the resource, new borrows see it as closed
  immediately. Existing borrows remain valid until the last borrowing
  context exits, including error exits.
- A close, collection or runtime shutdown releases the payload exactly
  once. Destructors cannot use the triggering call's context. At shutdown
  the runtime drops persistent roots and collects before running provider
  shutdown hooks and unloading shared libraries.

Run `make build/resources-test && build/resources-test` for the
[internal provider tests](../../tests/unit/resources.c).
