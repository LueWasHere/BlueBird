# C extensions · Phase 4.3 design

The compiler reads version 1 manifests and interfaces, validates mixed
modules and emits portable BBVM 0.2 dependencies. Both launchers
[load native providers](runtime.md#running-a-shared-library) on Linux x86-64
and ARM64. Providers can [invoke named callbacks](runtime.md#calling-bluebird-from-c)
on the VM thread. The [SDK guide](sdk.md) covers installation, registration generation and target compatibility.

**Each function in a module has exactly one implementation.** The author
chooses C or BlueBird per function. A module can mix them. The platform
selects a build of the same C implementation. It never selects a second
implementation in a different language.

- [C ABI 0.1 and 0.2, ownership and callbacks](abi.md)
- [BBVM 0.2 records, instructions and validation](bytecode.md)
- [Implementation order and acceptance tests](#acceptance)

## A mixed module

A project can place a directory named `vector` beside `main.bb`. It
contains `bluebird.toml`, `vector.bbi`, `vector.bb` and a library for each
supported target. The caller uses the existing import syntax.

```bluebird
from vector import dot_report

print(dot_report(2.0, 3.0, 4.0, 5.0))
```

The example prints `dot = 23`. The interface in `vector/vector.bbi` is the public contract. Both declarations
are visible to callers. Neither counts as a definition.

```bluebird
pub fn dot_product(x1: float64, y1: float64, x2: float64, y2: float64) -> float64
pub fn dot_report(x1: float64, y1: float64, x2: float64, y2: float64) -> string
```

The BlueBird implementation in `vector/vector.bb` calls the C export directly.

```bluebird
pub fn dot_report(x1: float64, y1: float64, x2: float64, y2: float64) -> string
    return f"dot = {dot_product(x1, y1, x2, y2)}"
```

The C library registers only `dot_product`. A second definition anywhere
in the same module, including a private BlueBird helper, is an error.
Two separate modules may still use the same name.

### Author manifest v1

```toml
format = 1

[module]
name = "vector"
version = "1.0.0"
interface = "vector.bbi"
source = "vector.bb"

[native]
abi = "0.1"
functions = ["dot_product"]

[native.targets]
linux-x86_64 = "native/linux-x86_64/vector.so"
linux-arm64 = "native/linux-arm64/vector.so"
```

The loader accepts a small TOML profile. Use the exact keys above in
any order within each table, one assignment per line. Allow blank lines,
spaces, tabs and whole-line `#` comments. Values are the literal integer 1,
double-quoted ASCII strings without escapes or a single-line array of such
strings. Reject unknown keys or tables, repeated entries, invalid UTF-8,
missing fields and unsupported format versions. Limit the manifest to 64 KiB.

- Require an ASCII identifier for the module name matching its directory and
  three decimal version components (each 0 through 65535, no leading zeros).
  Match versions exactly until a package resolver defines ranges.
- Require `interface` for manifest modules. Omit `source` for pure C modules.
  For pure BlueBird manifests omit both native tables. Ordinary sibling
  `.bb` modules still need neither interface nor manifest.
- The native tables appear together. Require a nonempty unique list of
  interface function names and at least one target. The table maps platform
  IDs to conventional shared libraries. Linux x86-64 and ARM64 use `.so`.
  Reserve `.dll` and `.dylib` for later platform loaders.
- Paths are relative to the module directory. Use slash-separated nonempty
  components containing letters, digits, underscores, dots and hyphens.
  Reject absolute paths, dot and parent components, NUL, wrong extensions,
  and symlinks resolving outside the module. Check each file when needed.
  A compiler can build portable images without a target library installed.

### Interface and name resolution

A `.bbi` accepts comments and one bodyless `pub fn` declaration per line.
Use the existing identifier and type spellings. Require unique function
names, unique parameter names, annotated parameters and an explicit result.
Allow optional `| !XxxxError`. Omitted effects retain the existing unrestricted
throw rule. No overloads, initializers, bodies, defaults, imports or executable
statements. The interface supports scalar types, list, dict, callable and
`ref T` parameters. Native functions that accept or return a
[`resource`](sdk.md#provider-owned-resources) require `abi = "0.2"` in
the native table. The manifest format stays at 1. Only a result may be `none`. Native classes, reference
results, closures and anonymous functions are deferred.

1. For a local import resolve a sibling `name.bb` or a sibling
   `name/bluebird.toml`. If both exist, report ambiguity. Keep existing
   standard library lookup and local shadowing. Never scan for loose libraries.
2. Parse the manifest and interface. Reserve native names in the module scope
   before checking the BlueBird bodies. Preserve declaration-before-use for
   ordinary BlueBird functions. Reject import cycles as today.
3. The native list assigns exactly those names to C. Every remaining
   declaration must have one public BlueBird definition. Compare parameter
   order, names, types, passing modes, result and effect. Reject missing,
   extra or conflicting definitions even when unused. Include the symbol
   and the conflicting source locations in diagnostics.
4. At runtime require the registered C exports to equal the native list,
   including signatures. A missing symbol, extra native export, incompatible
   signature or duplicate registration fails before user code runs. Only
   registered functions count. Internal C helpers are private.
5. Identical callers can test a pure C package and a pure BlueBird package
   in separate fixture roots. They must never both supply the same function
   in a single resolved module.

## Loading and distribution

The compiler links BlueBird bodies into the image. For each linked module
declaring native functions it records a logical dependency, even when the
caller selected only a BlueBird function. This conservative first version
does no reachability pruning inside a mixed module.

`check`, `build`, `inspect`, `disasm` and `verify` never open a shared library
through the dynamic linker or run extension code. Validate metadata and
bytecode before executing any native code. Report missing or incompatible
libraries at launch, with the module, target, expected and actual versions.

For source execution use the resolved project module directory. For saved
images use a host-configured trusted module root, supplied explicitly with
`--module-root DIR` or by a registered static provider. Resolve
`DIR/name/bluebird.toml` and compare identity, version, ABI and the native
contract with the image. Reject conflicting providers. Never load libraries
from a path embedded in bytecode or silently search the working directory.
Never download dependencies. Loading a library may execute constructors
before its registration can be checked. Only trust known providers.

Native loading is enabled for declared, resolved dependencies. Both launchers
accept `--no-native`. Reject any native dependency, including a static one,
before loading or initialization. Pure BlueBird programs and existing VM
built-ins still work. There is no fallback and this flag does not sandbox
file access. A crash in trusted C can terminate the process.

Keep manifest parsing and dependency identity in a reusable C component
shared by the compiler, standalone runtime and future `bbpkg`. Defer registry
access, solving, signing, lockfiles and archive installation until local
resolution and ABI diagnostics are stable.

## Acceptance

Work tests-first in this order. Each row is independently reviewable.

| Stage | Demonstration |
|---|---|
| Named functions | Assign, pass and call a named function. Reject incorrect arity, result use and reference modes. Preserve 0.1 fixtures. |
| Runtime and C headers | Build a static C fixture against public headers alone. Check rooted handles, stale tokens, cleanup and owner-thread enforcement. |
| Interfaces and linkage | Compile the vector caller without a shared library. Reject duplicate, missing, private, mismatched and ambiguous providers. |
| Dynamic loader | Run static and dynamic fixtures separately. Check wrong target, ABI mismatch, invalid metadata, missing exports and disabled native mode. Use a constructor marker to prove non-executing commands never load code. |
| Callbacks | Exercise BlueBird → C → BlueBird → C, forced GC, retained references, typed throws, fatal panics and cleanup. |
| SDK and release | Ship headers, build flags, examples and a compatibility matrix. Compare identical callers, results, errors and traces on Linux x86-64 and ARM64 in both launchers. Run regression and sanitizer suites. |

A later milestone can add native-backed classes. Direct FFI to
ordinary C libraries, precise callable signatures and worker-thread runtime
access require separate designs.
