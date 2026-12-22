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
The parser builds a syntax tree and resolution maps names to bindings.
Direct source execution uses the stack interpreter described below.
The [portable compiler](#portable-bytecode) shares the front end and
emits a separate slot-based instruction set.

## Memory and portability

Source text, tokens, bindings and bytecode use checked, growing buffers.
Offsets and instruction indices must fit a C `int`. The parser allocates
nodes in stable blocks. Branches are patched by instruction index so a
buffer relocation cannot invalidate a pending jump. Allocation failures
and oversized inputs terminate with an error.

Limits still include 127 bytes per token, 128 block and parser expression
levels, 256 nested expression nodes during resolution, 8,192 operand and
handler entries each, and 256 active frames including the main program.
A long sequence of `elif` clauses is processed iteratively.

Each entry point starts with a FRAME descriptor giving the number of
slots for parameters, locals and compiler temporaries. Slot numbering
starts at zero for each function, method, constructor and the main program.
Buffers are reused at each call depth and grow to the largest layout
seen there. Only the active layout is initialized and traced. Taking a
reference promotes the binding to a managed cell.

## Calls

A jump skips each function body during top-level execution. Calls push
arguments left to right. INVOKE saves a return address and whether the
caller needs a value. The callee stores parameters in reverse order
in its own frame. RET checks the result, leaves it on the shared operand
stack if requested, and resumes the caller. Earlier operands stay intact
during nested calls.

## Exceptions and collection

A try block records the current frame, operand stack height and handler
address. A throw pops the nearest handler and restores
that state before matching the error. Returning normally discards any
handlers belonging to the departing frame. Panic bypasses handlers.

Instances, strings, lists, dictionaries and promoted bindings use a nonmoving mark-and-sweep heap.
At instruction boundaries the VM checks an allocation threshold,
initially 64 KiB and then twice the surviving bytes plus 64 KiB.
It marks operand stack values and all binding slots in active frames,
including the main frame. A work list traces list elements without C
recursion. Sweep frees unreachable objects. Out-of-scope slots can keep
values alive until overwritten or their frame exits. A promoted slot points to a stable heap cell. Marking a cell traces
its value or the next reference in its chain. Reusing a frame clears
its slots without invalidating references held by callers.

Collection writes allocate a replacement backing array, preserving
value-copy semantics and stable iteration. This costs linear time per
update. Dictionary lookup currently scans alternating keys and values.

## Portable bytecode

The [BBVM 0.1 draft](../bytecode/) specifies the Phase 3 transition from
the current operand stack to indexed frame slots. Both `bluebird FILE.bbc` and
`bbvm FILE.bbc` verify before calling the same slot engine. The standalone
binary links the loader, verifier, portable heap and slot engine.
The source compiler and existing stack interpreter remain in `bluebird`.

The slot engine handles scalar operations, calls, errors, references,
strings, lists, dictionaries, class instances and checked scalar conversions.
The runners do not sandbox programs or limit loop iterations.

`bluebird build main.bb [-o main.bbc] [--strip]` reserves argument windows
before evaluating expressions left to right. The compiler assigns function
IDs before emission, patches function-relative byte offsets and writes
little-endian sections. It verifies a temporary file in the output directory
before renaming it over the destination. Default debug data contains the
source basename, statement locations and local symbols. The source text
is never embedded. Stripped images retain the names required by dispatch.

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

## Object execution

The resolver records class descriptors, member visibility and whether
each method uses a receiver. The compiler emits one constructor entry
per class, including a default entry for classes without an initializer.
Field defaults and the initializer run in the same new frame. The VM
keeps the receiver in that frame and traces it during collection.

Instances use the existing traced value array. Slot zero holds an optional
base instance. The remaining slots contain the declaring class's fields.
Method dispatch walks the class chain and selects the corresponding
receiver. This preserves different base and derived values for identically
named fields. Class metadata lives for the single-file compilation and
execution session. The current limits are 256 classes, 256 methods and
256 field descriptors across the program. Instance copying is limited to
128 nested levels.

A handler restores the operand stack and pushes the error for ordered
matching. A successful match consumes the error and binds it locally.
Exhausting the clauses raises it again. The VM checks declared error
types on frames exited during unwinding. A panic bypasses this path.
