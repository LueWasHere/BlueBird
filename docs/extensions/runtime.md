# Testing a static C extension

The [public header](../../include/bluebird.h) defines the experimental ABI 0.1.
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

## Current boundary

The host supplies signatures and calls registered functions directly. It must
root any returned value or error before the next collection. This fixture
does not implement interface file parsing, bytecode linkage, callbacks into
BlueBird, or shared library loading. Native code runs with host privileges.
See the [ABI design](abi.md) for the planned integration.
