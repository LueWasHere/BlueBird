# BlueBird documentation

**[Run your first program](getting-started/README.md)** · [Build a scoreboard](tutorial/README.md) · [Read and write files](stdlib/io.md) · [Manage packages with `bbpkg`](bbpkg/README.md)

These pages describe the compiler, VM and [`bbpkg`](bbpkg/README.md) package manager in this checkout. Use the same
branch for the documentation and the binaries, especially for experimental
BBVM 0.2 features.

## Programming in BlueBird

| I want to… | Start here |
|---|---|
| Build, check or run a program | [Getting started](getting-started/README.md) and [command reference](cli/README.md) |
| Choose a type or write a loop | [Language reference](language/README.md) |
| Share a binding across calls | [References](language/README.md#references-across-scopes) |
| Pass functions or import a helper | [Callables](language/README.md#named-functions-as-values) and [modules](language/README.md#local-modules) |
| Recover from a failure | [Guards and exceptions](language/README.md#guards-and-exceptions) |
| Define a class or override a method | [Classes](language/README.md#classes-and-methods) |
| Print, append, count bytes or convert a value | [Built-ins](builtins/README.md) |
| Look up a library function | [Standard library index](stdlib/README.md) |
| Open a TCP connection or listen on a socket | [TCP sockets](networking/README.md) |
| Write and run tests in BlueBird | [Test library](testing/README.md) |
| Add, pack, install or verify project dependencies | [Package manager (`bbpkg`)](bbpkg/README.md) |
| Find a complete program | [Example sources](../bluebird/examples/) |

## Extending and maintaining BlueBird

- [Linux C SDK](extensions/sdk.md), [mixed modules](extensions/README.md), [ABI](extensions/abi.md), [native runtime](extensions/runtime.md) and [linkage](extensions/bytecode.md)
- [Architecture](architecture/README.md), [bytecode specification](bytecode/README.md) and [package format (`bbpkg`)](bbpkg/README.md)
- [Testing guide](../tests/README.md) and [roadmap](../README.md#roadmap)

Run `make docs-test` from the repository root to check the programmer examples.
