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

    for ( i: int64 in 0..nth ) {
        a, b = b, a + b;
    }

    return a;
}
```

### Idiomatic Syntax Example
```BlueBird
fn fib_idiomatic(nth: Uint8) -> Uint64 | !ValueError
    guard nth <= 93 else
        panic ValueError("nth > 93 overflows Uint64")

    mut a: Uint64 = 0
    mut b: Uint64 = 1

    for _ in 0..nth
        a, b = b, a + b

    return a
```

---

### Program Speeds

There are no verified performance comparisons yet. The previous chart measured hand-written bytecode and has been retired. See [benchmarks](benchmarks/) for the source workload and measurement procedure.

---

## 🛠️ Build & Run
Prerequisites
* Make ≥ 4.3
* A C++17 (or higher) compiler

### Building

```bash
git clone https://github.com/LueWasHere/BlueBird.git
cd BlueBird
mkdir build && cd build
make all
```

Upon running ```make all```, the executable will be contained in ```./build/bluebird```

### Running

```bash
./<path-to-bluebird>/bluebird <path-to-source-file>.bb
```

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
│   ├── cli/             # File loading and command-line entry point
│   ├── lexer/           # Tokens and indentation
│   ├── parser/          # Statements and expressions
│   ├── ast/             # Syntax tree definitions
│   ├── semantic/        # Name resolution and scope checks
│   ├── compiler/        # Bytecode generation
│   ├── bytecode/        # Instruction definitions
│   ├── vm/              # Execution, operand stack and call frames
│   ├── runtime/         # Values and type checks
│   └── diagnostics/     # Error reporting
├── bluebird/
│   ├── examples/        # Runnable examples and language sketches
│   └── std/             # Reserved for the standard library
├── tests/
│   ├── unit/            # C runtime checks
│   ├── integration/     # End-to-end BlueBird programs
│   └── regression/      # Reproductions of past bugs
├── benchmarks/          # Source workloads
├── tools/               # Measurement scripts
└── docs/
    ├── language/        # Supported syntax and planned semantics
    └── architecture/    # Build, execution and bootstrap plans
```

See the [build and test instructions](docs/architecture/) and [current language subset](docs/language/).

---

## 🐦 Roadmap

BlueBird can compile and run a single `.bb` file on Linux. The C17 compiler
emits instructions in memory and the VM executes them in the same process.
The next goal is to make that path reliable and give the VM a portable
bytecode format. The standard library is still ahead.

Checked items describe behavior covered by the [test suite](tests/).
See the [language notes](docs/language/) for current syntax and the
[architecture notes](docs/architecture/) for implementation limits.

### 1. Language and compiler — in progress

- [x] Parse brace and indentation blocks, optional semicolons, expressions and interpolated strings.
- [x] Resolve local bindings and compile functions, loops, classes and exception handlers.
- [ ] Decide constructor syntax and document how constructors differ from ordinary methods.
- [ ] Reconcile the syntax sketches in examples 09, 10 and 99 with the grammar. Split deliberate errors into negative tests.
- [ ] Align the Build & Run section with the C17 Makefile and verify the instructions from a fresh checkout.
- [ ] Run both README Fibonacci examples in CI. Cover the typed loop header and verify results at 0, 1, 92 and 93, plus the expected error at 94.
- [ ] Include the file, line, column and offending source in compiler diagnostics. Test malformed and incomplete programs.

### 2. C runtime and interpreter — in progress

- [x] Execute recursive calls, checked arithmetic, control flow and typed exception handlers.
- [x] Support object construction, inheritance, visibility, value copies and explicit references.
- [x] Trace live values through frames, collections and escaped bindings with a nonmoving mark-and-sweep collector.
- [ ] Replace program-wide slot numbering with per-function layouts. Run a program with more than 256 bindings across functions.
- [ ] Remove the 64 KiB source and 8,192-instruction ceilings. Test large inputs and report resource exhaustion cleanly.
- [ ] Stress collection during nested calls, exception unwinding and repeated allocation. Verify memory use stabilizes after unreachable objects are collected.

### 3. Portable bytecode and C VM — planned

- [ ] Specify versioned opcodes, operand widths, byte order, constants and function and class metadata.
- [ ] Emit bytecode without host pointers. Load and execute it in a fresh process without the source file.
- [ ] Reject truncated files, invalid operands, bad jump targets and inconsistent stack depths before execution.
- [ ] Run the same bytecode on two architectures and compare output and errors with direct source execution.
- [ ] Automate clean builds, conformance tests and sanitizer runs for the C VM. Review the results before promoting `dev` to `master`.

### 4. Modules, libraries and tooling — planned

- [ ] Define imports, exports and name resolution. Compile a multi-file program and diagnose missing or cyclic imports.
- [ ] Ship tested string, math and file I/O modules under `bluebird/std/`.
- [ ] Define a versioned C extension interface. Run the same callers against BlueBird and C implementations, including callbacks that trigger collection.
- [ ] Build `bbpkg` for reproducible dependency installation and add editor highlighting and language-server diagnostics.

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
MIT License © 2025 [Adam S. Duncan](https://adamduncan.greyarea.icu)

---

## 🧭 Motto

> “Let your programs fly free as a bluebird”
