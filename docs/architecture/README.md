# Building BlueBird on Linux

Run these commands at the repository root with Make, a C17 compiler, and OpenSSL for the networking tests.

```sh
make
build/bluebird benchmarks/fib.bb
make test
make sanitize
make clean
```

The CLI loads the entry file and its local and standard library dependencies. The lexer records physical lines and indentation.
The parser builds a syntax tree and resolution maps names to bindings.

## Portable bytecode

The compiler lowers the resolved tree to [BBVM 0.1 or 0.2](../bytecode/).
For `bluebird FILE.bb`, the loader takes ownership of the emitted bytes
and verifies them in memory. No temporary file is needed. Source offsets
and parameter locations stay available for diagnostics with excerpts
and carets until execution ends.

Direct execution, `bluebird FILE.bbc` and `bbvm FILE.bbc` share the
verifier, slot engine, managed heap and [native loader](../extensions/runtime.md).
Both tools parse manifest and interface metadata. Only `bluebird` resolves
source programs and emits bytecode.
Each frame has indexed slots for arguments, locals and temporaries.

The slot engine handles scalar operations, calls, errors, references,
strings, lists, dictionaries, class instances and checked scalar conversions.
Both runners execute file instructions with the user's OS permissions.
The runners do not sandbox programs or limit loop iterations.

`bluebird build main.bb [-o main.bbc] [--strip]` reserves argument windows
before evaluating expressions left to right. The compiler assigns function
IDs before emission, patches function-relative byte offsets and writes
little-endian sections. It verifies a temporary file in the output directory
before renaming it over the destination. Default debug data contains the
project-relative path, statement and expression locations, and local symbols.
Source embedding requires `--embed-source`. Stripped images retain the
names required by dispatch. `--release` uses signed 32-bit immediate
operands for eligible integer literals independently of debug options.

The VM records each active function and call site in a bounded array.
On the first catch it stores a copy of the original trace with the managed
error and retains the message through a traced slot. Rethrowing that
error restores its original sites even after the earlier frames exit.
Constructing a new error from its message starts a fresh trace. The
diagnostic renderer looks up each PC in the verified location table and
prints names and PCs even when the table is absent.

For dynamic `+`, the compiler emits ADD_DYNAMIC and evaluates each
operand once. The VM chooses numeric addition or text concatenation
using the current values. SNAPSHOT captures list values or dictionary
keys in iteration order before a loop begins. Later collection writes
leave that snapshot intact. Locals and temporaries share the slot limit.

The verifier, slot engine and disassembler share one opcode table.
`inspect` and `disasm` operate only on verified images and never enter
the execution engine. The disassembler first marks branch and handler
targets, then writes labels and instructions. Both the compiler and
file-based disassembler publish output by renaming a sibling temporary
file after successful writes.

Each invocation creates fresh globals and an explicit chain capped at
4,096 active frames. Calls copy arguments into constrained slots. Throws
search handlers at the saved call site. Constructors resume the same
instruction after field initialization and after `init`. The result becomes
visible only after all direct bases have been constructed.

### Portable heap

A reference promotes a binding to a stable heap cell. The cell retains
the original type and immutability checks after the frame disappears.
Reads follow aliases. WRITE updates the target and ordinary assignment
replaces the alias. RESET detaches a slot without destroying escaped cells.
The compiler emits RESET on each successful range or collection iteration.
The VM installs a fresh binding on handler entry. Only taking a reference
promotes one of these bindings to a managed cell.

Collection updates allocate replacement storage. Instance copies include
fields and separate base state. Method calls borrow their receiver. Member
lookup, instance copying and formatting have a nesting limit of 128.

The nonmoving mark-and-sweep collector runs between instructions. Its
iterative worklist traces globals, frame slots and pending constructors
through cells, collections, instances and heap-owned string bytes.
Image constants borrow the loaded bytes. Temporary C values must be
stored in roots before the next instruction. A separate 128 MiB heap
limit includes transient allocations within an instruction. All remaining
objects are freed on normal completion or a fatal diagnostic.

`bluebird verify FILE.bbc` loads a complete image through `bb_load` and
releases it through `bb_free` without executing code. The loader owns
the bytes and parsed tables. It bounds files at 16 MiB, auxiliary
allocations at 128 MiB and frames at 4,096 slots. A 64-million-unit
work budget bounds repeated comparisons, handler scans and dataflow
propagation. These implementation limits can reject large valid programs.

The verifier decodes even unreachable functions, checks instruction
boundaries and intersects slot facts at joins. Exception edges use the
state before a call commits its result. Late dispatch, dynamic binding
types, runtime value ranges and global initialization still require
execution-time checks. Structural verification alone cannot establish
that a program is safe to run.

Set `BLUEBIRD_GC_STATS=1` to trace collections on stderr. Each line
reports live bytes after collection and the number of objects freed.

## Self-hosting and C libraries

The long-term target is a BlueBird implementation of the toolchain and
runtime. Keep a reproducible bootstrap path as components move out of C.

1. Use the C implementation to run a compiler written in BlueBird. Start
   with a lexer and compare its token streams against the C version.
2. Have that compiler compile itself. Rebuild with the resulting compiler
   and compare deterministic bytecode and conformance results. Keep a
   versioned bootstrap artifact and instructions for rebuilding it.
3. Move the VM and runtime to BlueBird once the native backend can build
   a standalone runtime. Test a clean bootstrap without an installed
   BlueBird toolchain before retiring the C implementation.

See the [Phase 4.3 design](../extensions/) for the proposed mixed-module
contract, callback lifecycle and bytecode changes.

Keep C extensions independent of the compiler implementation. Define a
versioned C ABI shared by the VM and native backend before shipping the
first extension. Expose opaque handles, rooted argument and result slots,
explicit retain/release operations for handles kept between calls, and a
status for propagating exceptions. A retained handle must keep its object
reachable during collection. Nonmoving objects can still be reclaimed.
Never publish the VM's internal Value or Frame layout as the ABI.

Use matching BlueBird and C implementations of a small library as the
acceptance test. Run identical callers against both, including a callback
that triggers collection while C retains a handle. C extensions run with
process privileges and require a build for each target platform.

## Object execution

An instance stores its fields followed by its direct base instances.
Method dispatch selects the appropriate receiver, keeping identically
named base and derived fields distinct. The receiver follows the arguments
in the callee's slots. Field initialization and `init` use separate frames.

Exception tables cover half-open instruction ranges. A throw unwinds
frames until a matching handler can bind the error. Panic bypasses all
handlers and terminates execution.
