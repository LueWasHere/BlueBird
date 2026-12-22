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
#### ☑ Syntax and language design
#### ☐ Core compiler and lexer
#### ☐ Bytecode interpreter
#### ☐ Standard library
#### ☐ Package manager (bbpkg)
#### ☐ IDE syntax highlighting + LSP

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
