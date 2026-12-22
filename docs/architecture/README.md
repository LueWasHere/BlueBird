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
8192 instructions including STOP.

For escaping references, promote captured cells to a managed heap. Start
with a nonmoving mark-and-sweep collector rooted in live frames, operand
stacks and globals. Trace references and object fields so cycles can be
collected. Keep ordinary locals in frames. File handles and other external
resources need explicit close operations regardless of collection timing.

The in-memory instruction struct contains host pointers. Never serialize
it directly. A portable format needs versioned opcodes, fixed-width
operands, specified byte order, a constant pool and validation before
execution. Keep the front end shared when adding a native backend.
Use the same source programs and expected diagnostics for both targets.
