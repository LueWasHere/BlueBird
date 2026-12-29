<p align="center">
  <img src="assets/bluebird.svg" width="156" alt="BlueBird mascot">
</p>

<h1 align="center">BlueBird Programming Language</h1>

<p align="center">
  <strong>No macros. No magic. Just flight.</strong>
</p>

<p align="center">
  <strong>master</strong> <a href="https://github.com/LueWasHere/BlueBird/actions/workflows/ci.yml?query=branch%3Amaster"><img src="https://github.com/LueWasHere/BlueBird/actions/workflows/ci.yml/badge.svg?branch=master" alt="C17 build and tests on master"></a>
  <strong>dev</strong> <a href="https://github.com/LueWasHere/BlueBird/actions/workflows/ci.yml?query=branch%3Adev"><img src="https://github.com/LueWasHere/BlueBird/actions/workflows/ci.yml/badge.svg?branch=dev" alt="C17 build and tests on dev"></a>
  <br>
  <a href="#quick-start">Quick start</a> ·
  <a href="docs/README.md">Documentation</a> ·
  <a href="#the-language">Language</a> ·
  <a href="#package-management">Packages</a> ·
  <a href="#portable-bytecode">Bytecode</a> ·
  <a href="#performance">Performance</a> ·
  <a href="#roadmap">Roadmap</a>
</p>

BlueBird is a lightweight programming language for people who like scripting
syntax and want to say exactly when a value is copied, shared, or constrained
to a type. Run a single source file directly or compile it once and take the
same bytecode from an x86-64 laptop to a Raspberry Pi.

```bluebird
fn make(n)
    local: int32 = n
    return ref local

counter = make(10)
@counter = 20
print(f"Value: {counter}")  # Value: 20
```

**Output**

```text
Value: 20
```

The reference keeps `local` alive after `make` returns. The `int32` constraint
travels with it. An out-of-range write still fails.

> **Phase 3 complete** · The C17 compiler, portable VM and [`bbpkg`](docs/bbpkg/README.md) package manager run on Linux x86-64
> and ARM64. BBVM is experimental. [Phase 4](#roadmap) now supports [local imports](docs/language/README.md#local-modules),
> the [standard library](bluebird/std/) and reproducible dependency management with [`bbpkg`](docs/bbpkg/README.md). Call functions like `trim()`,
> `gcd()` and `read_text()` directly without imports.

## Quick start

On Linux, install GNU Make, a C17 compiler such as GCC, `pkg-config` and OpenSSL development headers and libraries (on Ubuntu, `build-essential pkg-config libssl-dev`). The clone command
uses Git and GitHub CLI. OpenSSL is used by `bbpkg` for HTTPS downloads and by the network provider and test suite.

```sh
gh repo clone LueWasHere/BlueBird
cd BlueBird
make
./build/bluebird bluebird/examples/00_minimal.bb
```

You should see `ok`. Already cloned the repository? Start with `make` in the
project root. The default branch is `master`. For development, clone with
`gh repo clone LueWasHere/BlueBird -- --branch dev`.

| From the repository root | What happens |
|---|---|
| `./build/bluebird main.bb` | Compile, verify and run in memory. No file is written. |
| `./build/bluebird run main.bb` | Explicit form of the same command. |
| `./build/bluebird check main.bb` | Compile and verify without executing or saving an image. |
| `./build/bluebird build main.bb` | Write a verified `main.bbc` beside the source. |
| `./build/bbpkg install` | Install and lock dependencies declared in `bbpkg.toml` into `.bbpkg/modules`. |

## Documentation

[Start here](docs/README.md) · [Tutorial](docs/tutorial/README.md) · [CLI](docs/cli/README.md) · [Packages (`bbpkg`)](docs/bbpkg/README.md) · [Built-ins](docs/builtins/README.md) · [Standard library](docs/stdlib/README.md)

For example, see [file I/O](docs/stdlib/io.md) for text and binary modes, streaming, in-place edits and error handling.

## The language

BlueBird aims for readable, expressive code and predictable execution.
The compiler supports imperative programs, classes and function-based
composition. Its design favors visible decisions at the point of use.

| Decision | How it reads |
|---|---|
| Block style | Choose indentation or braces for each block. Close a braced block with `}`. Semicolons are optional. |
| Types | Untyped bindings can change type. An annotation fixes the type. Use explicit conversions between numeric families. |
| Memory | Assignment copies a value. `ref` shares a binding and `@` writes through it. A nonmoving mark-and-sweep collector reclaims unreachable objects. |
| [Guards](docs/language/README.md#guards-and-exceptions) | `guard condition` runs its block when true. `guard condition else` runs it when false. Parentheses and block style do not change this rule. Neither form exits automatically. |
| Failure | `throw` can be caught. `panic` terminates execution. These are language keywords, with no macro expansion. |
| Objects | `init` constructs an instance. Methods use `this` to access it and `super` to work with a base class. |

### Two ways to write Fibonacci

Both functions calculate the same value. The largest Fibonacci number
that fits in a `Uint64` is F(93). The test suite checks both versions at
that boundary and checks the panic at 94.

**Indentation and a guard with `else`**

```bluebird
fn fib_idiomatic(nth: Uint8) -> Uint64 | !ValueError
    guard nth <= 93 else
        throw ValueError("nth > 93 overflows Uint64")

    if nth == 0 { return 0 }

    mut a: Uint64 = 0
    mut b: Uint64 = 1

    for _ in 1..nth
        a, b = b, a + b

    return b

print(fib_idiomatic(10))
```

**Output**

```text
55
```

<details>
<summary><strong>Show the equivalent version with braces and semicolons</strong></summary>

```bluebird
fn fib_naive( nth: Uint8 ) -> Uint64 | !ValueError {
    guard ( nth > 93 ) { throw ValueError("Fibonacci overflow beyond 93rd term."); }

    if (nth == 0) { return 0; }

    mut a: Uint64 = 0;
    mut b: Uint64 = 1;

    for ( i: int64 in 1..nth ) {
        a, b = b, a + b;
    }

    return b;
}

print(fib_naive(10))
```

**Output**

```text
55
```

</details>

Explore the [language guide](docs/language/), [all 12 examples](bluebird/examples/)
or the [complete Fibonacci program](bluebird/examples/10_fib.bb).
Examples 06 and 07 deliberately end in errors to demonstrate diagnostics.

### Passing functions

Import a standard library function explicitly before passing it as a value.

```bluebird
from std.math import gcd

fn apply(operation: callable, a, b)
    return operation(a, b)

print(apply(gcd, 54, 24))  # 6
```

**Output**

```text
6
```

[Function values](docs/language/#named-functions-as-values) use the experimental
BBVM 0.2 callable instructions. Existing 0.1 images remain supported.

## C extensions

The experimental [C extension SDK](docs/extensions/sdk.md) supports Linux
x86-64 and ARM64. A module can combine BlueBird and C functions. Each
function has one implementation. The compiler reads its signature from a
`.bbi` interface and generates the C registration table on request.
[ABI 0.2 resources](docs/extensions/sdk.md#provider-owned-resources) let
extensions return opaque values with shared lifetimes. Existing ABI 0.1
providers can run alongside them.

Try the [vector example](bluebird/examples/vector/) from the repository
root after running `make`. BlueBird formats the result of a C dot product.

```sh
make -C bluebird/examples/vector BLUEBIRD="$PWD/build/bluebird"
./build/bluebird bluebird/examples/vector/main.bb
# dot = 23
```

Use `make install-sdk PREFIX="$HOME/.local/bluebird"` for a standalone
installation. Native libraries run with host permissions. Use
`--no-native` to reject native dependencies before initialization.

## Package management

[`bbpkg`](docs/bbpkg/README.md) manages reproducible project dependencies in
`bbpkg.toml`, pins SHA-256 digests in `bbpkg.lock`, packs and inspects
deterministic `.bbpkg` ZIP bundles, and materializes verified pure-BlueBird
or mixed C/BlueBird modules into a local module root (`.bbpkg/modules` by
default).

```sh
./build/bbpkg init
./build/bbpkg add --path ../vendor/mathx
./build/bbpkg add --archive vendor/geom-1.2.0.bbpkg
./build/bbpkg add --url https://example.test/mod-1.0.0.bbpkg
./build/bbpkg verify
./build/bluebird --module-root .bbpkg/modules main.bb
./build/bluebird build --module-root .bbpkg/modules main.bb -o main.bbc
./build/bbvm --module-root .bbpkg/modules main.bbc
```

Use `bbpkg install --frozen` in CI to require an exact lockfile match and
`bbpkg install --offline` to prohibit network requests. `bluebird` and `bbvm`
never read `bbpkg.toml`, fetch URLs, or search `.bbpkg/modules` implicitly;
pass `--module-root DIR` explicitly when running or building with installed
packages.

## Portable bytecode

The compiler and standalone runner share the same verifier and slot VM.
The compiler verifies output before replacing the destination.

```sh
./build/bluebird build bluebird/examples/10_fib.bb -o build/fib.bbc
./build/bluebird verify build/fib.bbc
./build/bbvm build/fib.bbc
```

A successful verification is silent. Invalid images produce a diagnostic
and a nonzero exit status. For pure BlueBird applications, copy the `.bbc` file
to another machine with a compatible `bbvm`. Both scalar and heap operations
run without the source. For native dependencies, provide a trusted module
root with the target libraries, manifests and interfaces via `--module-root DIR`.
The developer CLI also accepts `./build/bluebird build/fib.bbc`.

### Inspect a program

```sh
./build/bluebird inspect build/fib.bbc
./build/bluebird disasm build/fib.bbc -o build/fib.bba
```

Both commands verify the image without executing it. `inspect` summarizes
sections, functions, types and debug metadata. Omit `-o` from `disasm` to
print the listing. Compare the [small example](tests/bytecode/print.bba)
with the [listing syntax](docs/bytecode/#reading-a-bba-listing).

<details>
<summary><strong>Build options and runtime diagnostics</strong></summary>

Debug builds include project-relative source locations and local names.
Without `-o`, the compiler writes a sibling `.bbc` file.

| Build option | Effect |
|---|---|
| `--release` | Encode small integer literals directly in instructions. Debug data stays enabled by default. |
| `--no-source-map` | Keep local symbols while omitting paths and source locations. |
| `--strip` | Omit the debug section and debug-only constants. |
| `--embed-source` | Include the full source text, including comments, in the image. |
| `--absolute-paths` | Record the absolute source path instead of a project-relative path. |

Choose at most one of `--strip` and `--no-source-map`. Both conflict
with embedding source or recording absolute paths. Use `--release` with
any valid combination.

A runtime trace lists the function and bytecode program counter for each
frame, with source locations when available. Rethrowing a caught error
preserves its original trace. Verification checks the structure of a
program. Both launchers can read and modify files with your OS permissions.
Only run code you trust.

</details>

## Performance

### Current cross-language results (Optimization 12)

Across the 15-workload (30 compute-cell) cross-language suite on Linux x86-64
(commit `f16befa` vs. the December 22 baseline `7d82234`, GCC 15.2.0
`-O3 -DNDEBUG`, pinned core `4` on an Intel Core i7-12700H, 9 timed rounds after
2 warmups, 3 memory runs, output verified every run):

- **Standalone `bbvm`**: **1.129 ms** all-30 end-to-end geometric mean
  (**150.46×** faster than the Dec 22 baseline `169.890 ms`; **209.82×** on the
  15 large workloads `269.208 → 1.283 ms`, peaking at **342.66×** on
  `iter_fib(20,000)`), **0.630 ms** startup, **2,132 KB** peak RSS. That ranks
  **#3 of 11** end-to-end (2.6% behind Rust, **3.98×** faster than Lua 5.4, and
  **24.67×** faster than CPython 3.14).
- **BlueBird source (`bluebird`)**: **1.283 ms** all-30 end-to-end geometric
  mean (**133.44×** faster than `171.220 ms`; **189.06×** on the 15 large
  workloads `271.133 → 1.434 ms`), **0.639 ms** startup, **2,668 KB** peak RSS
  — **#4 of 11** end-to-end, ahead of LuaJIT, C++, and Go even while compiling
  from `.bb` source on every launch.

| Execution mode | All-30 E2E geomean (ms) | Large-15 E2E geomean (ms) | Startup (ms) | Peak RSS (KB) |
|---|---:|---:|---:|---:|
| C (`gcc -O3`) | 0.920 | 1.055 | 0.482 | 1,800 |
| Rust (`rustc -O`) | 1.100 | 1.234 | 0.649 | 2,136 |
| **BBVM (standalone)** | **1.129** | **1.283** | **0.630** | **2,132** |
| **BlueBird source** | **1.283** | **1.434** | **0.639** | **2,668** |
| LuaJIT 2.1 | 1.554 | 1.740 | 0.873 | 3,104 |
| C++ (`g++ -O3`) | 1.561 | 1.722 | 0.915 | 4,044 |
| Go | 1.695 | 1.893 | 1.052 | 6,812 |
| Lua 5.4 | 4.497 | 5.909 | 0.878 | 3,400 |
| Java 25 | 24.199 | 25.039 | 19.976 | 55,936 |
| CPython 3.14 | 27.860 | 34.893 | 9.828 | 10,084 |
| Node.js 22 | 73.728 | 74.465 | 71.025 | 63,804 |

Representative large workloads (median end-to-end milliseconds, lower is faster):

| Workload | BlueBird source | BBVM | C | Rust | LuaJIT | Lua 5.4 | CPython |
|---|---:|---:|---:|---:|---:|---:|---:|
| Startup | 0.639 | 0.630 | 0.482 | 0.649 | 0.873 | 0.878 | 9.828 |
| Integer arithmetic (500,000) | 2.721 | 2.562 | 2.416 | 2.498 | 5.352 | 6.270 | 83.169 |
| Float arithmetic (200,000) | 2.210 | 2.152 | 1.547 | 1.589 | 2.141 | 3.732 | 36.820 |
| Recursive Fibonacci (26) | 1.503 | 1.299 | 0.844 | 1.031 | 2.055 | 7.734 | 20.904 |
| Prime sieve (5,000) | 0.873 | 0.798 | 0.576 | 0.697 | 0.908 | 1.158 | 10.843 |
| Matrix multiply (48×48) | 1.068 | 0.988 | 0.617 | 1.092 | 1.168 | 3.722 | 25.147 |
| Call overhead (500,000) | 1.679 | 1.323 | 1.039 | 1.295 | 2.175 | 11.768 | 46.306 |
| GC pressure (300,000) | 1.373 | 1.292 | 2.325 | 3.393 | 1.463 | 23.761 | 56.029 |

These gains come from compact 16-byte `FastIns` lowering and computed-goto
dispatch, basic-block escape analysis (SRA), compact 16-byte `Scalar` slots,
unboxed `int64`/`float64` lists, a non-moving segregated 32 KiB slab +
mark-bitmap GC, and a zero-dependency Linux x86-64 JIT (with loop register
caching, hoisted unboxed list access, and register-passed pure `int64` calls).
The JIT can be disabled at runtime with `BBVM_NO_JIT=1` or at build time with
`-DBB_NO_JIT`, and non-x86-64 targets (including ARM64) use the portable C17
slot VM. Note that the end-to-end table above includes process startup (which
heavily penalizes Java and Node.js); see the full report for in-process
steady-state timings alongside BlueBird's `estimated_workload_ms`.

[Full Opt 12 report (all 16 workloads and 11 modes)](benchmarks/optimization/opt12-jit2-linux-x86_64.md) ·
[Opt 12 summary CSV](benchmarks/optimization/opt12-jit2-linux-x86_64_summary.csv) ·
[Optimization history](benchmarks/optimization/history.md) ·
[Methodology](benchmarks/METHODOLOGY.md)

### Earlier VM optimization results (Round 1)

Median runtime fell **58.8% for source execution** and **58.7% for standalone
`bbvm`** across 30 compute cases after the initial VM optimizations. A separate
51-sample startup recheck measured a 0.3% increase for source execution and
effectively unchanged startup for standalone `bbvm`.

The before-and-after comparison ran on one pinned Linux x86-64 core with
GCC 15.2.0 and `-O3 -DNDEBUG`. Each build ran nine alternating samples per
compute case and execution mode, with output verified.

[Integration results and methodology](https://github.com/LueWasHere/BlueBird/pull/15) ·
[Optimization measurements](benchmarks/optimization/)

### Historical comparison across 11 execution modes

These historical timings predate the optimizations documented in the [measurement history](benchmarks/optimization/history.md). To measure a development build, follow the [benchmark protocol](benchmarks/METHODOLOGY.md#collecting-new-results).

In this run, BlueBird launched quickly, then lost ground as the work grew. CPython finished
all 30 compute cases faster. Precompiled BBVM stayed within 2% of BlueBird
source in every compute case, so the VM is the first place to investigate.

| Program | BlueBird source | BBVM | C | Lua 5.4 | CPython |
|---|---:|---:|---:|---:|---:|
| Startup | 0.478 | 0.447 | 0.371 | 0.667 | 8.207 |
| Recursive Fibonacci (26) | 216.597 | 215.707 | 0.673 | 6.926 | 17.878 |
| Prime sieve (5,000) | 183.702 | 183.032 | 0.431 | 0.956 | 9.251 |

Median milliseconds from launch to exit over nine runs on one Linux
i7-12700H core. Lower is better. BlueBird has no in-process timings in this run.

[All 16 workloads and 11 modes](benchmarks/results/cross-language-expanded-linux-x86_64.md) ·
[Heatmap](benchmarks/results/timings.svg) · [Method and data](benchmarks/)

### BlueBird and CPython scripts

This earlier run used different build flags and CPU affinity.

**Four of eight programs finished in under a millisecond from BlueBird
source.** CPython finished the four longer workloads faster. The difference
matters when choosing between a short command and a computation that spends
most of its time in a loop.

Median wall time in **milliseconds** for a fresh process, from launch to
exit. Lower is faster. Bold marks the faster of the two default source
commands. The other columns show how precompiling BlueBird and disabling
Python's `site` initialization affect the comparison.

| Workload | BlueBird source | CPython | Prebuilt BBVM | CPython `-S` |
|:--|--:|--:|--:|--:|
| Hello World | **0.536** | 8.134 | 0.473 | 5.149 |
| Iterative Fibonacci · 47 | **0.566** | 8.325 | 0.526 | 5.222 |
| FizzBuzz · 100 lines | **0.684** | 8.316 | 0.613 | 5.272 |
| ISBN-13 · 4 codes | **0.644** | 8.267 | 0.545 | 5.323 |
| Recursive Fibonacci · 22 | 32.793 | **10.104** | 32.219 | 6.901 |
| Sum of squares · 100,000 | 59.973 | **16.144** | 59.838 | 12.731 |
| Euclidean GCD · 10,000 pairs | 57.181 | **12.280** | 57.648 | 8.720 |
| Count primes · 10,000 | 107.817 | **13.142** | 107.321 | 9.954 |

On the four ISBNs, the BlueBird script took **0.644 ms** and CPython took
**8.267 ms**. Counting primes through 10,000 reversed the result. CPython
took **13.142 ms** and BlueBird took **107.817 ms**. The short runs include
interpreter startup, so they tell us little about arithmetic throughput.

<sub>Linux x86-64 · Intel Core i7-12700H · GCC 15.2 · CPython 3.14.4 ·
24 timed launches per cell after three warmups · output checked every time</sub>

[Paired programs and methodology](benchmarks/) ·
[Raw timings](benchmarks/linux-x86_64.json) ·
[Benchmark runner](tools/compare.py)

## Verified platforms

| Platform | Phase 3 verification |
|---|---|
| Linux x86-64 | Built the C17 toolchain and recorded the reference images, output, diagnostics and exit status. |
| Linux ARM64 · Raspberry Pi 5 | Rebuilt all **848 images** byte for byte and ran the transferred files with both runners. |

The comparison covers default and release builds, each with and without
debug information. Both architectures produced matching results.
[Repeat the cross-architecture checks](tests/bytecode/#cross-architecture-verification)
or read the [BBVM 0.1 specification](docs/bytecode/).

## Testing and development

```sh
make test
make sanitize
make clean
make
```

`make test` runs C unit tests and the BlueBird regression suite, including CLI checks, examples, both README
functions and bytecode conformance. `make sanitize` rebuilds and tests with
GCC's address and undefined behavior sanitizers. The last two commands
restore a normal build. See the [test guide](tests/) and
[architecture notes](docs/architecture/#portable-bytecode) for limits.

<details>
<summary><strong>Run the smallest hand-assembled bytecode fixture</strong></summary>

```sh
build/bluebird verify tests/bytecode/print.bbc
build/bluebird tests/bytecode/print.bbc
build/bbvm tests/bytecode/print.bbc
```

The verifier is silent and each runner prints `42`.

</details>

<details>
<summary><strong>Project structure</strong></summary>

```text
.
├── Makefile             # Build from the repository root with make (C17)
├── src/
│   ├── core/            # Checked growable storage
│   ├── cli/             # File loading and command-line entry point
│   ├── lexer/           # Tokens and indentation
│   ├── parser/          # Statements and expressions
│   ├── ast/             # Syntax tree definitions
│   ├── semantic/        # Name resolution and scope checks
│   ├── compiler/        # Bytecode generation
│   ├── bytecode/        # Instructions, BBVM loader and verifier
│   ├── vm/              # Slot execution, call frames and managed heap
│   ├── runtime/         # Source types, literals and class metadata
│   ├── bbpkg/           # Package manager, .bbpkg archives and lockfiles
│   └── diagnostics/     # Error reporting
├── bluebird/
│   ├── examples/        # Runnable examples and language sketches
│   └── std/             # Standard library modules
├── tests/
│   ├── stress/          # Runtime and memory workloads
│   ├── unit/            # C runtime checks
│   ├── integration/     # End-to-end BlueBird programs
│   ├── bytecode/        # Portable image fixtures and conformance
│   ├── programs/        # Source programs with expected output
│   ├── rejects/         # Expected errors
│   └── regression/      # Reproductions of past bugs
├── benchmarks/          # Source workloads
├── tools/               # Measurement scripts
└── docs/
    ├── README.md        # Documentation index
    ├── getting-started/ # Build and run a first program
    ├── tutorial/        # Guided projects
    ├── builtins/        # Statements and conversions
    ├── stdlib/          # Public functions by module
    ├── cli/             # Compiler and VM commands
    ├── bbpkg/           # Package manager reference and bundle specification
    ├── extensions/      # C ABI, native modules and SDK
    ├── bytecode/        # Experimental BBVM file and instruction specification
    ├── language/        # Supported syntax and planned semantics
    └── architecture/    # Build, execution and bootstrap plans
```

</details>

## Language Breakdown

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="https://bluebird-stats.the-gawage.com/api/v1/languages.svg?repo=LueWasHere/BlueBird&amp;branch=master&amp;theme=dark">
  <img alt="BlueBird language statistics" src="https://bluebird-stats.the-gawage.com/api/v1/languages.svg?repo=LueWasHere/BlueBird&amp;branch=master&amp;theme=light">
</picture>

[View raw statistics](https://bluebird-stats.the-gawage.com/api/v1/languages.json?repo=LueWasHere/BlueBird&branch=master)

These statistics are generated independently from `master` because GitHub Linguist doesn’t yet recognize BlueBird.

## Roadmap

The [test suite](tests/) covers the completed milestones. The
[language guide](docs/language/) describes what runs today.

<details>
<summary><strong>Phase 1 complete · Language and compiler</strong></summary>

- [x] Parse brace and indentation blocks, optional semicolons, expressions and interpolated strings.
- [x] Resolve local bindings and compile functions, loops, classes and exception handlers.
- [x] Use the dedicated `init` keyword for constructors and `fn` for ordinary methods.
- [x] Run all 12 current examples, including 09, 10 and 99, and check deliberate errors separately.
- [x] Verify the C17 build and quick start from a fresh checkout.
- [x] Test both README Fibonacci examples through term 93 and check the expected error at 94.
- [x] Run the strict test suite and sanitizers on pushes and pull requests targeting `dev` or `master`.
- [x] Include the file, line, column and offending source in compiler diagnostics. Test malformed and incomplete programs.

</details>

<details>
<summary><strong>Phase 2 complete · C runtime and interpreter</strong></summary>

- [x] Execute recursive calls, checked arithmetic, control flow and typed exception handlers.
- [x] Support object construction, inheritance, visibility, value copies and explicit references.
- [x] Trace live values through frames, collections and escaped bindings with a nonmoving mark-and-sweep collector.
- [x] Replace program-wide slot numbering with per-function layouts. Run a program with more than 256 bindings across functions.
- [x] Remove the 64 KiB source and 8,192-instruction ceilings. Test large inputs and report resource exhaustion cleanly.
- [x] Stress collection during nested calls, exception unwinding and repeated allocation. Verify memory use stabilizes after unreachable objects are collected.

</details>

<details>
<summary><strong>Phase 3 complete · Portable bytecode and C VM</strong></summary>

The [BBVM 0.1 specification](docs/bytecode/) defines the proposed slot machine and file format. The verifier runs against the fixture corpus in CI.

- [x] Add [golden images, malformed inputs and source parity tests](tests/bytecode/).
- [x] Pass `make bytecode-conformance` with the portable compiler and both runners.
- [x] Lower expressions to frame slots and implement global reads and explicit global writes.
- [x] Build `.bbc` files with debug information enabled by default.
- [x] Inspect verified images and summarize their sections and declarations.
- [x] Disassemble `.bbc` files into readable `.bba` listings.
- [x] Share the verifier and execution engine between `bluebird` and standalone `bbvm`.
- [x] Execute scalar images with calls, branches, globals and error handlers in a fresh process.
- [x] Trace escaped references, collections, strings and instances with nonmoving mark-and-sweep GC.
- [x] Execute field initialization, constructors, inheritance and method dispatch in both runners.
- [x] Implement checked scalar casts in the slot VM.
- [x] Emit portable bytecode from source and test source-free round trips.
- [x] Reject truncated files, invalid operands, bad jump targets and uninitialized slot reads before execution.
- [x] Verify direct source parity and retire the stack interpreter.
- [x] Compare runtime errors across source, debug and stripped execution. Check expression locations for failed casts.
- [x] Run the same bytecode on two architectures and compare output and errors with direct source execution.
- [x] Automate clean builds, conformance tests and sanitizer runs for the C VM.
- [x] Preserve original throw locations through catch and rethrow, with function names and PCs in stripped builds.
- [x] Separate release optimization from source mapping, source embedding and symbol stripping.
- [x] Check decimal string conversions consistently across all four build profiles.
- [x] Test explicit collection writes, receiver evaluation order and escaped loop and catch bindings.
- [x] Complete the Phase 3 audit and verify the corrected release candidate on x86-64 and ARM64.

</details>

### Phase 4 · Modules, libraries and tooling

- [x] Define [local function imports, exports and name resolution](docs/language/README.md#local-modules). Compile a [multi-file program](bluebird/examples/modules/) and diagnose missing or cyclic imports.
- [x] Ship tested [string, math, file I/O, collection and path modules](bluebird/std/).
- [x] Implement the [C extension specification](docs/extensions/) with one implementation per function, mixed BlueBird/C modules and checked callbacks. Run identical callers against separate BlueBird and C fixtures under GC pressure.
- [x] Stage a relocatable [C SDK](docs/extensions/sdk.md), generate registrations from interfaces and verify the mixed vector example on Linux x86-64 and ARM64.
- [x] **[Programmer documentation](docs/README.md).** Link a getting-started guide and tutorial from this README. Cover the language, CLI, built-ins and each standard library module. Document every public function’s signature, parameters, return value, exceptions, limits and related functions. Run examples in CI and check their expected output.
- [x] **[File handles and binary I/O](docs/stdlib/io.md#open).** Extend `std.io` with `open(path, mode)` for text and binary files. Keep `read_text`, `write_text` and `append_text` as whole-file shortcuts.
  - [x] Support reading, writing, appending, exclusive creation and read/write access. Read lines or bounded chunks and write raw byte buffers without converting them to text.
  - [x] Support `seek`, `tell`, `truncate`, `flush` and `close`. Define cleanup on errors, end-of-file behavior, partial reads and writes, and `IOError` handling for invalid operations.
  - [x] Test binary round trips with embedded zeros and invalid UTF-8, in-place edits, closed handles and streaming files larger than the whole-file read limit. Include runnable examples in the library reference.
- [x] **Networking library (`net`).**
  - [x] Build the [Linux TCP socket foundation](docs/networking/README.md) on x86-64 and ARM64, with resource-backed sockets, IPv4 and IPv6, timeouts, and packed bytes.
  - [x] Add hostname resolution, address fallback, exact transfers, and write-side shutdown.
  - [x] Parse [HTTP/1.1 requests and responses](docs/networking/README.md#http11-parser), including fragmented and chunked messages.
  - [x] Ship a [plain HTTP/1.1 client](docs/networking/README.md#http11-client) for one request per connection.
  - [x] Add a [plain HTTP/1.1 server adapter](docs/networking/README.md#http11-server-adapter) that parses requests, calls a handler, writes framed responses, and closes connections on errors or timeouts.
  - [x] Complete HTTP transport helpers.
    - [x] Support bounded server connection reuse and pipelining.
    - [x] Reuse client connections for sequential requests and retire sockets on close or error.
    - [x] Stream fixed-length client uploads and fixed-length or close-delimited downloads in bounded chunks.
    - [x] Decode chunked client responses incrementally and return trailer fields.
    - [x] Stream fixed-length server request and response bodies through callbacks.
  - [x] Add [UDP sockets](docs/networking/README.md#udp-datagrams) with explicit peer addresses and tests for packet boundaries, empty datagrams, and truncation.
  - [x] Add [OpenSSL-backed TLS clients](docs/networking/README.md#tls-and-https) with certificate and endpoint identity verification.
  - [x] Document supported protocols and limits, add runnable examples, and verify package builds and loopback suites on Linux x86-64 and ARM64.
- [ ] **BlueBird test library.** Start after the networking library.
  - [x] Add [named cases, assertions, filtering, and pass/fail reporting](docs/testing/README.md), including a nonzero exit for failed suites.
  - [x] Add per-case fixtures with setup, teardown, and independent error reporting.
  - [x] Add [test-file discovery and per-file timeouts](docs/testing/README.md#discover-test-files-from-the-cli).
  - [x] Add [temporary directories, subprocess execution, and bounded output capture](docs/testing/README.md#subprocesses-and-temporary-directories).
  - [x] Add bounded binary fixture creation and comparison helpers and sorted file enumeration.
  - [x] Port the language and diagnostic corpus, original examples, module tests, runtime stress tests, executable documentation, and standard library tests.
  - [x] Port the native SDK and extension tests, plus the TCP, UDP, HTTP, and TLS loopback suites.
  - [x] Port supplemental bytecode diagnostics, CLI checks, extended file I/O, and bootstrap regressions. [See migration coverage.](docs/testing/README.md#repository-regression-suite)
  - [x] Verify the Python and BlueBird suites side by side on Linux x86-64, including source execution, compiled images, and standalone `bbvm`.
  - [x] Switch the test targets and CI to the BlueBird runner, retire the superseded Python tests, and document how to add cases.
- [x] **Package manager (`bbpkg`).**
  - [x] Specify [`bbpkg.toml`, `bbpkg.lock`, `.bbpkg` archives, and `--module-root` resolution](docs/bbpkg/README.md).
  - [x] Implement deterministic `.bbpkg` ZIP archive packing, inspection, and strict extraction validation with SHA-256 digests.
  - [x] Implement `bbpkg.toml` and `bbpkg.lock` parsing, local path and archive installation, `--frozen`, `--offline`, `update`, `verify`, and `list`.
  - [x] Add loopback-tested HTTP/1.1 and OpenSSL-backed HTTPS package fetching with certificate, hostname, timeout, and size verification.
  - [x] Integrate `--module-root` into `bluebird` source compilation (`run`, `check`, `build`) and verify parity across direct `.bb`, compiled `.bbc`, and standalone `bbvm` (including native modules and `--no-native`).
- [ ] **Editor highlighting and language-server diagnostics.**
  - [ ] Add a TextMate syntax grammar and language configuration for `.bb` and `.bbi` files with tokenization fixtures.
  - [ ] Build a standalone stdio JSON-RPC language server (`bb-lsp`) that publishes bounded `bluebird check` diagnostics without modifying compiler static state.

#### Long-term compiler diagnostics

- [ ] Report multiple independent problems in one compilation, recovering after errors without flooding the user with follow-on messages.
- [ ] Highlight related source locations, explain why the code failed and suggest concrete corrections. Distinguish safe edits from suggestions that depend on intent.
- [ ] Test diagnostic quality against real mistakes, including misspelled names, incompatible types and missing delimiters.

### Phase 5 · Native execution and self-hosting

- [ ] Run the VM conformance suite against a native backend using the same compiler front end.
- [ ] Port the compiler to BlueBird in stages, starting with token-for-token lexer comparisons.
- [ ] Bootstrap the compiler from a documented seed, rebuild it with itself and compare outputs.
- [ ] Move the runtime and VM to BlueBird while preserving the C extension interface.

## Contributing

Pull requests are welcome on `dev`. Open an issue before a major change
so we can discuss the design. Include tests for the behavior you change.

## License

[MIT](LICENSE) © 2025 Adam S. Duncan

<p align="center"><em>“Let your programs fly free as a bluebird”</em></p>

The [BlueBird mascot](assets/bluebird.svg) is credited in the
[third-party notices](THIRD_PARTY_NOTICES.md).
