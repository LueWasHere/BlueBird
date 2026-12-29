# BlueBird C extension SDK

The experimental SDK targets little-endian Linux x86-64 and ARM64. Build
providers with a C17 compiler and GNU Make. Use a normal build for distribution.
Sanitizer builds are for testing.

## Install and run the example

From a clean checkout, install into a user-owned directory.

```sh
make
make install-sdk PREFIX="$HOME/.local/bluebird"
export PATH="$HOME/.local/bluebird/bin:$PATH"
bluebird sdk --target
bluebird sdk --abi
```

`make install` is an alias of `make install-sdk`. Run `make all` as your
normal user first. To copy the already built SDK without rebuilding, use
`make stage-sdk`. Use `make uninstall` with the same `PREFIX` and
`DESTDIR` to remove the installed files. Shared directories are retained.

To stage an installation for packaging, use
`make install-sdk PREFIX=/usr/local DESTDIR="$PWD/build/stage"`.
Move the complete prefix together. The tools locate headers and standard
modules relative to the executable. An explicit BLUEBIRD_STDLIB still
overrides the standard module directory.

Copy the installed example into a writable directory and build it there.

```sh
work=$(mktemp -d)
cp -R "$HOME/.local/bluebird/share/bluebird/examples/vector" "$work/"
cd "$work/vector"
make
bluebird main.bb
bluebird build main.bb -o main.bbc
bluebird --module-root . main.bbc
bbvm --module-root . main.bbc
```

All three launches print `dot = 23`. The interface declares two functions.
C implements `dot_product` and BlueBird implements `dot_report`. Each
target needs its own shared library. Both targets can run the same bytecode.

Only use trusted source directories and module roots. Library constructors
can run before registration. Native code has host permissions. Pass
`--no-native` to reject dependencies before loading. This leaves the
normal file permissions of BlueBird programs unchanged.

## Generate registrations

From the example directory, run `bluebird sdk generate vector` to inspect
the C header on standard output. The argument is the module directory
containing bluebird.toml. The command reads the interface and checks mixed
definitions without opening shared libraries. It emits only the entries
assigned to C. It does not execute the program or type-check BlueBird bodies.
Run `bluebird check main.bb` for the caller and imported bodies.

1. Include the generated header once in the provider translation unit.
2. Implement each declared `static BBStatus bb_impl_NAME(BBContext *)`.
3. For ABI 0.1 export `bb_module_init_v1`. Check `bb_compatible`, then call
   `bb_register_exports(api, module, state, shutdown)`. Pass NULL for
   unused state and shutdown. Keep per-runtime data in module state.
4. Regenerate when the interface, manifest or SDK changes. Compile a
   position-independent shared library with the public headers. Do not
   link the compiler or VM objects into the provider.

The example Makefile runs the equivalent of these commands.

```sh
set -e
dir="vector/native/$(bluebird sdk --target)"
mkdir -p "$dir"
bluebird sdk generate vector > "$dir/exports.h"
cc $(bluebird sdk --cflags) -I"$(bluebird sdk --include-dir)" -I"$dir" \
    vector/provider.c $(bluebird sdk --ldflags) -o "$dir/vector.so"
```

The flags are separate from the include directory so callers can quote
paths correctly. The target query describes the running compiler. For
cross-compilation, use the target compiler, sysroot and manifest target
directory explicitly. The generated header contains no machine addresses
or filesystem paths.

## Provider-owned resources

`bluebird sdk --abi` reports the newest supported provider ABI, currently
0.3. Select the ABI for each package using `abi = "0.2"` under `[native]`.
Keep `format = 1`. Regenerate the registration header. A 0.1 provider can
keep using its original binary, manifest and initializer.

Declare your functions in the package interface, for example:

```text
pub fn create(n: int32) -> resource
pub fn read_box(item: resource) -> int32 | !ClosedError
pub fn close_box(item: resource) -> none
```

Export the versioned initializer below. Use the common API through
`table->base`. Keep per-runtime mutable state in the module.

```c
static _Atomic(const BBApiV2 *) resources;
static _Atomic(const BBApi *) api;

BBStatus bb_module_init_v2(const BBApiV2 *table, BBModule *module) {
    if (!bb_compatible_v2(table)) return BB_PANIC;
    resources = table;
    api = &table->base;
    return bb_register_exports(table, module, NULL, NULL);
}
```

Each operation returns a `BBStatus`. Use a nonzero 32-bit kind assigned by
the provider. A mismatched provider or kind is a fatal contract violation.

| API field | Ownership |
|---|---|
| `resource_adopt(ctx, kind, payload, destroy, &handle)` | Supply a non-null payload and a `void destroy(void *)` function. On success return the handle through `api->result`. On failure the provider must dispose of the payload. |
| `resource_borrow(ctx, handle, kind, &ptr)` | Pass the address of a `void *`. A successful call with a null pointer means closed. Raise a domain error before dereferencing. A non-null pointer stays valid until this native invocation returns, even across callbacks. Never store it for later calls. |
| `resource_close(ctx, handle, kind)` | Close all aliases immediately. Repeated calls succeed. Destruction waits for outstanding borrows. |

Copies, including collection elements, share identity. Explicit close is
preferred. Unreachable or retained resources are also cleaned up exactly
once by collection or shutdown before provider state is destroyed. Destructors
must not call the VM. Retain a handle and borrow again for later use.
`resource` is opaque and cannot be constructed with a cast or integer.

The repository includes a [tested C provider](../../tests/extensions/box/provider.c)
and [BlueBird callers](../../tests/selftest/test_resources.bb). Run `make test`
from the checkout to exercise both provider versions together.

## Compatibility

| Property | Linux x86-64 | Linux ARM64 |
|---|---|---|
| Manifest target | linux-x86_64 | linux-arm64 |
| Provider | ELF64 x86-64 .so | ELF64 AArch64 .so |
| Native ABI | 0.1 through 0.3, LP64 | 0.1 through 0.3, LP64 |
| Manifest format | 1 | 1 |
| Bytecode with native dependencies | BBVM 0.2 | BBVM 0.2 |
| Entry point | bb_module_init_v1 or bb_module_init_v2 | bb_module_init_v1 or bb_module_init_v2 |
| BBApi / BBApiV2 / BBApiV3 size | 256 / 280 / 296 bytes | 256 / 280 / 296 bytes |

The installed bluebird_abi.h lists the exact field offsets and validates
them at compile time. Both targets use 64-bit handles, 32-bit status values
and an 8-byte pointer alignment. Runtime compatibility requires the expected
major and minor, zero flags and sufficient table size. Regenerate and rebuild a provider when changing its declared ABI.

Calls are synchronous on the VM owner thread. Local handles expire at
return. Retain values needed later and release them once. Propagate
callback throws and panics after cleaning up. The native nesting limit
is 64 frames within the VM's 4096-frame limit.

## Release checks

Run `make test` and `make sanitize` on the development host. Restore a
clean normal build before staging. The SDK tests relocate an installation,
compile providers outside the checkout, compare the two image launchers,
and check errors, native traces and the pure BlueBird equivalent. On the
second architecture, compare generated headers and images, run the same
callers with a target-specific library, and compare output and error traces.


## Packed bytes

Set `abi = "0.3"` under `[native]`, export `bb_module_init_v3`, and declare
`bytes` parameters and results in the `.bbi` interface. The generated
registration helper accepts a `const BBApiV3 *`.

- `api->bytes(ctx, data, size, &handle)` copies octets into an immutable
  BlueBird value. Pass `NULL` with size zero for an empty value. The provider
  can reuse or free its input buffer after the call returns.
- `api->bytes_view(ctx, handle, &data, &size)` borrows a contiguous read-only
  view of a bytes value for the current native invocation. Its local handle
  keeps the view valid across callbacks and garbage collection. Copy the
  data for use beyond the invocation. Use the explicit size, including for
  buffers that contain zeros or invalid UTF-8.

### Shared API pointers

Images can initialize one shared provider concurrently. A provider using
a process-wide API pointer must publish and read it atomically, including
during shutdown. Use `static _Atomic(const BBApi *) api;` for a common
immutable host table. For distinct host tables keep state per module instance.
Each call still uses its own context.
