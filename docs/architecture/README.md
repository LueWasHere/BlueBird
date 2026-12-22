# Building BlueBird on Linux

Run these commands at the repository root with Make, a C17 compiler and Python 3 for tests.

```sh
make
build/bluebird benchmarks/fib.bb
make test
make sanitize
make clean
```

The CLI reads one file. The lexer records physical lines and indentation.
The parser builds a syntax tree. Resolution maps names to slots before the
compiler emits instructions. The VM executes those instructions with a
value stack and a table of binding cells. Diagnostics terminate this
single-file process. The implementation is single-use and has no external
bytecode loader.

## Memory and portability

For now all cells live for the run. Strings borrow storage from the token
array. The resolver rejects references from outer bindings to inner locals.
Limits are 64 KiB per file, 8191 tokens, 127 bytes per token, 4096 nodes,
128 block levels including the root, 256 slots including loop bounds and
8192 instructions including STOP. The VM has 8192 operand entries and
256 frames including the main program. Slots are numbered across the
whole program. Each frame currently reserves the entire slot range.

## Calls

A jump skips each function body during top-level execution. Calls push
arguments left to right. INVOKE saves a return address and whether the
caller needs a value. The callee stores parameters in reverse order
in its own frame. RET checks the result, leaves it on the shared operand
stack if requested, and resumes the caller. Earlier operands stay intact
during nested calls.

The planned collector will manage escaping cells on the heap. Start
with a nonmoving mark-and-sweep collector rooted in live frames, operand
stacks and globals. Trace references and object fields so cycles can be
collected. Keep ordinary locals in frames. File handles and other external
resources need explicit close operations regardless of collection timing.

The in-memory instruction struct contains host pointers. Never serialize
it directly. A portable format needs versioned opcodes, fixed-width
operands, specified byte order, a constant pool and validation before
execution. Keep the front end shared when adding a native backend.
Use the same source programs and expected diagnostics for both targets.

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
