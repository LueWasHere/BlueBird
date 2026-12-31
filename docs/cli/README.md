# Command reference

[Documentation](../README.md) · [First program](../getting-started/README.md)

Run these executables from the repository root using the prefix `./build/`.
Use `bluebird --help`, `bbvm --help` or `bluebird sdk --help` to see usage.

| Command | Effect |
|---|---|
| `bluebird [run] FILE.bb` | Compile, verify and execute in memory. |
| `bluebird check FILE.bb` | Check source and dependencies without running the program or saving bytecode. Warn about possible typed fallthrough, explicit main calls and detectable writes to temporary copies. |
| `bluebird check --trace-imports FILE.bb` | Print resolved dependency paths to standard error, including automatic imports. |
| `bluebird check --package MODULE_DIR` | Check a manifest, interface, definitions and imports without running the package. |
| `bluebird check --deployment FILE.bb` | Check native manifests, signatures and target libraries without loading them. For bytecode use `--module-root DIR FILE.bbc`. Dynamic loader dependencies and provider startup are checked only at runtime. |
| `bluebird --version` or `bbvm --version` | Show the build identifier and supported image versions. |
| `bluebird build FILE.bb [-o FILE.bbc]` | Save verified bytecode. The default output is a sibling file with the extension replaced. |
| `bluebird [run] FILE.bbc` or `bbvm FILE.bbc` | Run a compiled image. Only the compiler accepts source. |
| `bluebird verify FILE.bbc` | Check the image without executing it. |
| `bluebird inspect FILE.bbc` | Examine sections, symbols and metadata. |
| `bluebird disasm FILE.bbc [-o FILE.bba]` | Print a [listing](../bytecode/README.md#reading-a-bba-listing) or save it to a file. |
| `bbpkg COMMAND` | Pack, inspect, install, and verify reproducible dependencies. See [`bbpkg`](../bbpkg/README.md). |

## Build profiles

Debug metadata is on by default. Add flags after the source path.

- `--release` encodes small integers directly. It can accompany any debug profile.
- `--strip` removes debug information and debug-only constants.
- `--no-source-map` drops source locations but keeps local names.
- `--embed-source` stores source files including comments. `--absolute-paths`
  records full paths. Both can expose private information.

Use at most one of `--strip` and `--no-source-map`. Neither combines with
`--embed-source` or `--absolute-paths`.

```sh
./build/bluebird build bluebird/examples/00_minimal.bb -o demo.bbc --release
./build/bluebird inspect demo.bbc
./build/bluebird disasm demo.bbc -o demo.bba
./build/bbvm --no-native demo.bbc
```

## Libraries and diagnostics

The compiler looks for `bluebird/std` relative to its build directory.
Set `BLUEBIRD_STDLIB` to a trusted alternative library directory if needed.
Source imports resolve beside the importing file. Program file operations
use the process working directory.

Place execution flags before the input file. `--module-root DIR` selects a
trusted module root for saved images and for resolving non-sibling source
imports in `run`, `check`, and `build` (see [native runtime](../extensions/runtime.md)
and [`bbpkg`](../bbpkg/README.md)). `--no-native` rejects native dependencies. File access still uses your OS permissions. A runtime trace
shows function names and program counters, plus source locations when
available. Rebuild without stripping to diagnose a failure.

For extension authors, `bluebird sdk generate MODULE_DIR` writes registration
code to stdout. Use one query at a time with `bluebird sdk` to get the target
(`--target`), ABI version (`--abi`), header directory (`--include-dir`),
compiler flags (`--cflags`) or linker flags (`--ldflags`).
See the [SDK guide](../extensions/sdk.md) for a complete build.

## Image names and output streams

The compiler recognizes regular files beginning with the four bytes `BBVM`
even without the `.bbc` suffix. The suffix still selects the image reader
for a damaged image. Use `-o -` with `build` or `disasm` to write to stdout.
The compiler verifies a built image before streaming it. New regular outputs
respect the process umask. Replacing a file preserves its permission bits.

The build identifier defaults to `git describe --always --tags` in a checkout
and `development` for an unversioned source archive. Set `VERSION` when packaging.
