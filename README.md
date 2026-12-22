<img id="bluebird logo" style="align: center;">![BlueBird Logo](BlueBird.png)</img>

# 🕊️ BlueBird Language

BlueBird is a modern, lightweight programming language focused on **clarity, speed, and expressive syntax**.  
It blends the elegance of high-level scripting with the precision and structure of systems programming.

> **"No macros. No magic. Just flight."**

---

## ✨ Features

- **Simple, readable syntax** — indentation and explicit keywords make code natural to write and easy to read.  
- **No macros** — BlueBird favors keywords (`panic`, `throw`, `guard`) over hidden metaprogramming.  
- **Strong typing** with flexible inference and explicit conversions.  
- **Graceful error handling** with exceptions and panics as first-class citizens.  
- **Multi-paradigm** — write imperative, object-oriented, or functional code freely.  
- **Portable runtime** — designed for small, efficient binaries.

---

## 🧩 Example

### "Clean" Example
```BlueBird
fn fib_naive( nth: Uint8 ) -> Uint64 | !ValueError {
    guard ( nth > 93 ) { panic ValueError("Fibonacci overflow beyond 93rd term."); }

    if (nth == 0) { return 0; }

    mut a: Uint64 = 0;
    mut b: Uint64 = 1;

    for ( i: int64 in 1..nth ) {
        a, b = b, a + b;
    }

    return b;
}
```

### Idiomatic Syntax Example
```BlueBird
fn fib_idiomatic(nth: Uint8) -> Uint64 | !ValueError
    guard nth <= 93 else
        panic ValueError("nth > 93 overflows Uint64")

    if nth == 0 { return 0 }

    mut a: Uint64 = 0
    mut b: Uint64 = 1

    for _ in 1..nth
        a, b = b, a + b

    return b
```

---

### Program Speeds

There are no verified performance comparisons yet. The previous chart measured hand-written bytecode and has been retired. See [benchmarks](benchmarks/) for the source workload and measurement procedure.

---

### Language Breakdown

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="https://bluebird-stats.the-gawage.com/api/v1/languages.svg?repo=LueWasHere/BlueBird&amp;branch=master&amp;theme=dark">
  <img alt="BlueBird language statistics" src="https://bluebird-stats.the-gawage.com/api/v1/languages.svg?repo=LueWasHere/BlueBird&amp;branch=master&amp;theme=light">
</picture>

[View raw statistics](https://bluebird-stats.the-gawage.com/api/v1/languages.json?repo=LueWasHere/BlueBird&branch=master)

These statistics are generated independently from `master` because GitHub Linguist doesn’t yet recognize BlueBird.

---

## 🛠️ Build & Run

On Linux, build with GNU Make and a C17 compiler such as GCC. The test
suite requires Python 3. The clone command below uses Git and GitHub
CLI (`gh`). The development branch is `dev`.

From a new directory, clone the project with GitHub CLI and run Make
from the repository root.

```bash
gh repo clone LueWasHere/BlueBird -- --branch dev
cd BlueBird
make
./build/bluebird bluebird/examples/00_minimal.bb
```

The example prints `ok`. To run your own program, replace the example
path with the path to your `.bb` file. If you already have a checkout,
start with `make` in the project root.

Use `./build/bluebird check main.bb` to compile and verify without running
the program or writing an image. `./build/bluebird run main.bb` is the
explicit form of direct execution.

### Compile a portable program

```sh
./build/bluebird build bluebird/examples/10_fib.bb -o build/fib.bbc
./build/bluebird verify build/fib.bbc
./build/bbvm build/fib.bbc
```

The standalone runner needs only the compiled file. You can also run
`./build/bluebird build/fib.bbc`. Without `-o`, the compiler writes a
sibling `.bbc` file. Debug locations and local names are included by
default. Add `--strip` to omit them. The compiler verifies the image
before replacing the destination.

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

Runtime errors include a call trace. Each frame identifies the function
and bytecode program counter. Source locations appear when available.

### Inspect and disassemble bytecode

```sh
./build/bluebird inspect build/fib.bbc
./build/bluebird disasm build/fib.bbc -o build/fib.bba
```

Both tools verify the image without running it. `inspect` summarizes
sections, functions, types and debug information. Omit `-o` to print
the assembly listing in your terminal. See the [smallest example](tests/bytecode/print.bba)
and the [listing syntax](docs/bytecode/#reading-a-bba-listing).

### Tests

```bash
make test
make sanitize
make clean
make
```

`make test` runs the C unit tests and the strict CLI suite, including the
[examples](bluebird/examples/) and both Fibonacci functions above.
`make sanitize` rebuilds and runs the suite with GCC's address and
undefined-behavior sanitizers. The final two commands restore a normal
build. See the [test guide](tests/) for individual programs.

---

## 📜 Philosophy

BlueBird rejects the trend of hidden abstraction layers and cryptic macro magic.
It aims for explicitness, intentional design, and error transparency.
Every construct should say what it means - no more, no less.

---

## 🧠 Design Principles
| Principle                | Description                                                      |
| ------------------------ | ---------------------------------------------------------------- |
| **Readability First**    | Code should read like a statement of intent, not an incantation. |
| **No Hidden Behavior**   | No automatic memory juggling, no implicit conversions.           |
| **Native Safety**        | You can touch memory, but you’ll *know* when you do.             |
| **Keywords over Macros** | `panic`, `throw`, `guard` - simple, clear, and visible.          |

---

## 🧰 Project Structure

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
│   └── diagnostics/     # Error reporting
├── bluebird/
│   ├── examples/        # Runnable examples and language sketches
│   └── std/             # Reserved for the standard library
├── tests/
│   ├── stress/          # Runtime and memory workloads
│   ├── unit/            # C runtime checks
│   ├── integration/     # End-to-end BlueBird programs
│   └── regression/      # Reproductions of past bugs
├── benchmarks/          # Source workloads
├── tools/               # Measurement scripts
└── docs/
    ├── bytecode/        # Experimental BBVM file and instruction specification
    ├── language/        # Supported syntax and planned semantics
    └── architecture/    # Build, execution and bootstrap plans
```

See the [build and test instructions](docs/architecture/) and [current language subset](docs/language/).

---

## Verified platforms

BBVM 0.1 has been tested on **Linux x86-64 and ARM64 (Raspberry Pi 5)**.
The ARM64 compiler reproduced every image from the x86-64 verification
run byte for byte across default and release builds, each with and without
debug data. Both runners executed the transferred
images with matching output, exit status and diagnostics across architectures.
See [cross-architecture verification](tests/bytecode/#cross-architecture-verification)
to repeat the comparison.

## 🐦 Roadmap

BlueBird can compile and run a single `.bb` file on Linux. The C17 compiler
emits instructions in memory and the VM executes them in the same process.
Phase 3 targets the [BBVM 0.1 draft](docs/bytecode/). Verify a portable file with
`build/bluebird verify tests/bytecode/print.bbc`. Success is silent. Invalid
images produce a diagnostic and a nonzero exit status. Both runners execute scalar and heap operations
without a source file. Each command below prints `42`.

```sh
build/bluebird tests/bytecode/print.bbc
build/bbvm tests/bytecode/print.bbc
```

Running a `.bb` file compiles and verifies BBVM bytecode in memory.
It uses the same slot VM as `.bbc` files and leaves no bytecode file behind.
See the [architecture notes](docs/architecture/#portable-bytecode) for
current limits. The standard library is still ahead.

Checked items describe behavior covered by the [test suite](tests/).
See the [language notes](docs/language/) for current syntax and the
[architecture notes](docs/architecture/) for implementation limits.

### 1. Language and compiler — initial goals complete

- [x] Parse brace and indentation blocks, optional semicolons, expressions and interpolated strings.
- [x] Resolve local bindings and compile functions, loops, classes and exception handlers.
- [x] Use the dedicated `init` keyword for constructors and `fn` for ordinary methods.
- [x] Run all 12 current examples, including 09, 10 and 99, and check deliberate errors separately.
- [x] Verify the C17 build and quick start from a fresh checkout.
- [x] Test both README Fibonacci examples through term 93 and check the expected error at 94.
- [x] Run the strict test suite and sanitizers on pushes and pull requests targeting `dev` or `master`.
- [x] Include the file, line, column and offending source in compiler diagnostics. Test malformed and incomplete programs.

### 2. C runtime and interpreter — initial goals complete

- [x] Execute recursive calls, checked arithmetic, control flow and typed exception handlers.
- [x] Support object construction, inheritance, visibility, value copies and explicit references.
- [x] Trace live values through frames, collections and escaped bindings with a nonmoving mark-and-sweep collector.
- [x] Replace program-wide slot numbering with per-function layouts. Run a program with more than 256 bindings across functions.
- [x] Remove the 64 KiB source and 8,192-instruction ceilings. Test large inputs and report resource exhaustion cleanly.
- [x] Stress collection during nested calls, exception unwinding and repeated allocation. Verify memory use stabilizes after unreachable objects are collected.

### 3. Portable bytecode and C VM — portable compilation and tooling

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
- [ ] Complete the final Phase 3 audit before promoting `dev` to `master`.

### 4. Modules, libraries and tooling — planned

- [ ] Define imports, exports and name resolution. Compile a multi-file program and diagnose missing or cyclic imports.
- [ ] Ship tested string, math and file I/O modules under `bluebird/std/`.
- [ ] Define a versioned C extension interface. Run the same callers against BlueBird and C implementations, including callbacks that trigger collection.
- [ ] Build `bbpkg` for reproducible dependency installation and add editor highlighting and language-server diagnostics.

#### Future compiler diagnostics — long term

- [ ] Report multiple independent problems in one compilation, recovering after errors without flooding the user with follow-on messages.
- [ ] Highlight related source locations, explain why the code failed and suggest concrete corrections. Distinguish safe edits from suggestions that depend on intent.
- [ ] Test diagnostic quality against real mistakes, including misspelled names, incompatible types and missing delimiters.

### 5. Native execution and self-hosting — long term

- [ ] Run the VM conformance suite against a native backend using the same compiler front end.
- [ ] Port the compiler to BlueBird in stages, starting with token-for-token lexer comparisons.
- [ ] Bootstrap the compiler from a documented seed, rebuild it with itself and compare outputs.
- [ ] Move the runtime and VM to BlueBird while preserving the C extension interface.

---

## 🤝 Contributing

Pull requests are welcome!
For major changes, open an issue first to discuss what you'd like to change.
Make sure to update tests as appropriate.

---

## ⚖️ License
[MIT + NO CLAUDE (MITNC-1.0)](LICENSE) © 2025 [Adam S. Duncan](https://adamduncan.greyarea.icu)

---

## 🧭 Motto

> “Let your programs fly free as a bluebird”
