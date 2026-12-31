# BBVM 0.1 — portable bytecode specification

**Experimental draft including Phase 4 file instructions.** The [C implementation](../architecture/)
uses this format for both direct source execution and saved images.

A conforming reader must accept version 0.1 exactly, subject to documented
resource limits. Reject any violation of this document before execution
where statically decidable. Dynamic contract failures terminate execution
unless explicitly specified as throws. Experimental revisions may break
compatibility. Starting with 1.0, preserve meanings within a major version,
never reuse retired opcode numbers and reject unsupported required features.

## Implemented 0.2 subset

This document specifies 0.1. The reader also accepts a limited 0.2 profile
for [function values](../language/#named-functions-as-values). The version
minor becomes 2 and required sections 9 (SIGNATURE), 10 (MODULE) and
11 (EXTERNAL) describe [native linkage](../extensions/bytecode.md).
Programs with only BlueBird functions use empty vectors. Reference parameters
use slot flag 2 and require a writable cell of the declared type.
Descriptor 20 denotes a callable. Descriptor 25 denotes an opaque
[provider resource](../extensions/bytecode.md#records). Native declarations
using it require ABI 0.2. No new constant tags are valid.

In 0.2 descriptor 26 denotes immutable bytes in BlueBird bindings and
results, including reference parameters. Native signatures require ABI 0.3 for this descriptor.
CAST to 26 accepts a string, bytes or a list of integers in 0..255.
CAST to 16 accepts only bytes and copies the integers into a new list.
CAST to string preserves raw bytes. Version 0.1 rejects both new CAST
targets and descriptor 26. For bytes, SNAPSHOT preserves the sequence,
LEN counts bytes and indexed reads return signed integers. Writes fail.
ADD_DYNAMIC concatenates two byte sequences. Equality compares contents.

| Hex | Instruction | Operands |
|---|---|---|
| b0 | LOAD_FUNCTION | D kind:u32 functionID:u32 |
| b1 | CALL_INDIRECT | D? S args |
| b2 | CALL_EXTERNAL | D? externalID args |
| b3 | PREP_ARG | D S |
| c4 | OPEN_FILE | D IOError:typeID S S |

OPEN_FILE takes a verified named `IOError` descriptor, string path and
string mode. Success produces an opaque shared handle in an untyped slot.
Failure throws before assignment. The handle is a runtime value only and
cannot appear as a constant or descriptor. BORROW_RECEIVER and INVOKE
accept handles for the [file methods](../stdlib/io.md#handle-methods).
The collector closes unreachable handles. Explicit close invalidates
all copies. This instruction requires the experimental 0.2 profile.
Rebuild the runtime before running newly compiled programs that include
`std.io`. Older 0.1 and 0.2 programs remain readable.

Kind 0 selects a free function other than the entry. Kind 1 selects an external.
The verifier tracks known targets through straight-line local moves. It
rejects provable argument-count mismatches and captures of NONE. Dynamic
dispatch checks the actual target again, including on paths that merge.
A throw reaches handlers before the destination is assigned. In mixed
programs an untyped variable holding a class still invokes the existing
constructor path. A class cannot be stored in a typed callable slot.
0.1 images continue to reject these opcodes and descriptor 20.

## Execution model

A `.bbc` image contains one linked program. Start with fresh globals and
invoke its entry function once. The compiler lowers top-level statements
into that function followed by a call to a declared zero-argument free
function `main`, if present, discarding its result. An explicit call still
runs where written. Reject a parameterized automatic main in this profile.
Normal entry completion succeeds. Uncaught errors and fatal diagnostics fail.

Each call allocates an indexed array of slots for parameters, locals and
temporaries. Recursion creates distinct frames. The call stack retains the
caller, call site, continuation and result destination. Arithmetic operates
directly on slots. For example `ADD @2, @0, @1` reads two values and writes
their sum. No operand stack or physical register layout is exposed.

Evaluate source operands left to right. Snapshot an earlier value into a
temporary before evaluating a later expression that might change it.
Parallel assignment snapshots all right sides before writing. Lower
short-circuit expressions to branches. Read all instruction inputs before
committing its destination, even when indices coincide.

## Binary grammar

All integers are little-endian. Signed fields use two's complement.
`u8/u16/u32/u64` widths are in bits. Fields are packed in declaration order.
Bare fields are u32. `vector(T)` means a u32 count followed by that many T
records. IDs are zero-based indices within their respective tables.
Offsets and lengths count bytes. No host addresses, implicit terminators,
alignment gaps or native structs occur on disk. Reserved bits must be zero.
`ABSENT = 0xffffffff` is legal only where specified.

| Header byte | Field | Required value or meaning |
|---:|---|---|
| 0 | magic[4] | 42 42 56 4d (hex, BBVM) |
| 4 | major:u16 | 0 |
| 6 | minor:u16 | 1 |
| 8 | features | required bits, 0x02 for runtime error recovery and 0x04 for dictionary pairs, 0x08 for checked operations |
| 12 | sectionCount | number of directory records |
| 16 | directoryOffset | 32 |
| 20 | entry | free function ID, zero parameters, result NONE |
| 24 | fileSize:u64 | exact input length |

Each 24-byte directory record is `id, flags, offset:u64, length:u64`.
Bit 0 means required. IDs must be unique, nonzero and strictly increasing.
Payloads follow the directory contiguously in directory order through EOF.
Offsets are absolute. Skip unknown optional sections after validating
bounds. Reject unknown required sections. Consume each known section exactly.

| ID | Section | Payload | Required bit |
|---:|---|---|---:|
| 1 | CONST | vector(Constant) | 1 |
| 2 | TYPE | vector(NamedType) | 1 |
| 3 | GLOBAL | vector(Global) | 1 |
| 4 | FUNC | vector(Function) | 1 |
| 5 | CLASS | vector(Class) | 1 |
| 6 | CODE | concatenated function bytes | 1 |
| 7 | EXCP | vector(Handler) | 1 |
| 8 | DEBUG | Debug | 0 |

### Constants and descriptors

A Constant begins with a u8 tag. The payload follows immediately.
Tags in a range correspond to the listed types in ascending order.

| Decimal tag | Type | Payload |
|---|---|---|
| 1 | bool | u8, 0 or 1 |
| 2–5 | int8, int16, int32, int64 | signed integer of named width |
| 6–9 | Uint8, Uint16, Uint32, Uint64 | unsigned integer of named width |
| 10–11 | float32, float64 | finite IEEE 754 binary32 or binary64 |
| 12–13 | Ufloat32, Ufloat64 | same, nonnegative |
| 14 | char | one ASCII byte (0–127), materialized as a string |
| 15 | string | vector(u8), valid UTF-8 |

Strings may contain zero bytes. A name is a string constant ID with nonempty
content and no NUL. Compare names by bytes. Constants are immutable.

Type descriptors use 1–15 above, 16 list, 17 dictionary, 18 Error,
19 class object and `256 + i` for named type i. A NamedType is
`name, kind:u8, classID`. Kind 1 identifies an instance class with matching
name and ID. Kind 2 identifies a named error ending in Error with ABSENT
classID. Require unique names, exactly one instance descriptor per class,
and no redeclaration of built-ins. Named IDs must stay below `0xfffffffe`.
Descriptor 0 means unconstrained. Other encodings are invalid except below.

**`none` is strictly a return descriptor.** Only Function.result can encode
`NONE = 0xfffffffe`. It requires completion without a value. There is no
none literal, object, slot type, argument, constant, comparison or nullable
encoding. An unconstrained result permits either completion form. A typed
value result requires a matching value. Using a missing result as a value
fails. ABSENT in a call destination discards the result independently of
the return contract.

### Bindings and functions

`Global = name, type, flags`. `Slot = type, flags`. Bit 0 of binding flags
means immutable after initialization. Other bits are reserved. Global
names are unique. All globals begin uninitialized.

```text
Function = name, owner, flags:u16, arity:u16, slotCount, result, effect,
           codeStart, codeLength, Slot[slotCount]
Class    = name, vector(baseClassID), vector(Field), vector(methodFunctionID)
Field    = name, type, flags
```

Function owner is ABSENT for free functions or a class ID. Flag bits 0–3
mean instance receiver, private, constructor and field initializer respectively.
Free functions have zero flags. Class method lists contain each owned
function exactly once. Constructors and field initializers are mutually
exclusive instance functions returning NONE, at most one each per class.
The initializer takes zero arguments. Reserve `init` for constructors.
Other names are unique within each function namespace. Effect 0 or 18
allows any throw. A named error descriptor restricts escaping throws.

Arguments occupy the first arity slots by value. For instance functions
the next slot holds the receiver, constrained to the owner instance type,
with no rebinding allowed. Other slots begin uninitialized. Require enough
slots. Code ranges relative to CODE partition it in function ID order.
Each function has nonempty code and begins at relative PC zero.

Field flags share binding bit 0 and add bit 1 for private. Field IDs follow
declaration order within their owner. Include fields introduced by `init`.
Base IDs must be distinct and precede the derived class. Each direct base
has distinct state. Construction runs field initialization then `init`,
or requires zero arguments if `init` is absent. BASE initializes each
declared base once during construction. Reject missing or repeated base
initialization and premature base access. Resolve members on the receiver
first, then recursively in declared base order. A derived method overrides
a matching name. Private access requires the declaring owner. Static
methods accept a class or instance. Preserve receiver mutability through
dispatch and base access. See [language rules](../language/).

## Instructions

Each instruction begins with `opcode:u8, modes:u8` followed by exactly the
listed operands, packed left to right. Opcode numbers are hexadecimal.
Only D (including D?), S and L consume mode bits. Number these operands from zero in
appearance order. Bits 2i and 2i+1 encode operand i as a two-bit integer.
Unused bits must be zero.

| Mode | Assembly | u32 interpretation |
|---:|---|---|
| 0 | @n | current frame slot |
| 1 | $n | global binding |
| 2 | %n | constant ID |
| 3 | #n | signed i32 immediate extended to int64 |

D is a destination slot (mode 0). D? also permits ABSENT for discard.
S is a source in any mode. L is a binding in mode 0 or 1. Other operands
are raw u32 fields unless marked. `args` expands to `base, count:u16`,
a consecutive slot range, base zero for an empty range. A target is a
function-relative byte PC at an instruction start. A member is a name
constant ID. Multiple opcodes on one row share a layout in listed order.

| Hex | Mnemonic | Operands | Action |
|---|---|---|---|
| 00 | NOP | — | advance |
| 01 | RET_NONE | — | complete without a result |
| 02 | RET | S | return a value copy |
| 03 | RET_REF | L | return a binding reference |
| 10 | RESET | D | replace a nonparameter local with a fresh uninitialized binding |
| 11 | MOV | D S | assign a value copy |
| 12 | STORE_GLOBAL | globalID S | assign a global |
| 13 | LINK_GLOBAL | globalID L | expose an entry local as a global binding |
| 20–24 | ADD SUB MUL DIV MOD | D S S | arithmetic in operand order |
| 25–26 | NEG POS | D S | numeric sign |
| 27 | ADD_DYNAMIC | D S S | resolve BlueBird `+` using current values |
| 30–35 | EQ NE LT LE GT GE | D S S | compare, produce bool |
| 36 | NOT | D S | invert bool |
| 37 | RANGE_CHECK | S S | require signed or unsigned integer bounds |
| 38 | SEARCH_EQ | D S S | test comparable scalar equality, otherwise return false |
| 40 | JMP | target | unconditional branch |
| 41–42 | JT JF | S target | branch on true or false |
| 50 | CALL | D? functionID args | invoke free function |
| 51 | INVOKE | D? L member args | dispatch ordinary method |
| 60 | CLASS | D classID | load class object |
| 61 | NEW | D S args | construct class object’s instance |
| 62 | GET | D S member | copy field or error property |
| 63 | SET | L member S | assign field |
| 64 | BASE | classID args | construct direct base of current receiver |
| 65 | SUPER | D? classID member args | invoke on initialized direct base |
| 66 | BORROW_FIELD | D L member | retain a nested method receiver |
| 67 | BORROW_RECEIVER | D L | retain the selected instance or class before evaluating arguments |
| 70 | LIST | D args | build list in order |
| 71 | DICT | D args | alternating keys and values, even count |
| 72 | INDEX | D S S | read collection at index or key |
| 73 | PUT | L S S | write collection at index or key |
| 74 | APPEND | L S | append value copy to list |
| 75 | LEN | D S | length as int64 |
| 76 | KEYS | D S | list of keys in insertion order |
| 77 | SNAPSHOT | D S | snapshot list values or ordered dictionary keys, or preserve bytes in 0.2 |
| 78 | PUT_REF | L S S | update an indexed collection through a required alias |
| 79 | APPEND_REF | L S | append to a list through a required alias |
| 7a | PAIRS | D S | snapshot a dictionary as alternating keys and values in insertion order |
| 80 | REF | D L | bind a fresh alias to a cell |
| 81 | WRITE | L S | assign through an alias |
| 82 | REBIND_REF | D L | redirect an existing binding to another cell |
| 90 | ERROR | D type S | create error with string message |
| 91 | THROW | S | propagate error |
| 92 | PANIC | S | terminate immediately |
| a0 | CAST | D type S | checked scalar conversion |
| a1 | FORMAT | D S | render using print formatting |
| a2 | CONCAT | D S S | concatenate strings |
| a3 | REPR | D S | render with quoted and escaped strings |
| c0 | SERVICE | serviceID:u16 args | invoke runtime service |
| c1 | READ_FILE | D S | read path into an empty or singleton list |
| c2 | WRITE_FILE | D S S | replace path contents with bytes, return success |
| c3 | APPEND_FILE | D S S | append bytes to path, return success |

ADD_DYNAMIC concatenates two strings, two errors, or one of each,
using each error’s message. Numeric operands use ADD semantics. Other
pairs fail. SNAPSHOT returns a list independent of subsequent collection
updates. In 0.1 only lists and dictionaries are iterable. ADD, CONCAT and KEYS
retain their more specific contracts. Earlier readers reject images
containing the new opcodes.

Reject every unassigned opcode, including reserved module range b0–bf.
Service 0 is `print`, emitting argument renderings separated by one space
and ending with LF. Reject other services. This is a bootstrap facility
until standard library linkage exists.

File instructions require string sources. Reject statically known mismatches
during verification and check dynamic sources before touching the filesystem.
READ_FILE returns a singleton list containing the bytes on success, including
an empty string for a zero-length file. Failure returns an empty list in the status-returning form.
WRITE_FILE and APPEND_FILE create missing files and return a boolean.
When the enclosing function declares a named `IOError` effect, these instructions propagate failures as that error with the path and cause. Other callers receive the original list or boolean status. The [standard library](../../bluebird/std/) exposes catchable
`IOError`. Both runners use ordinary host permissions and the current working
directory. Only regular files are supported. Reject empty paths, embedded NUL
in paths, paths longer than 4095 bytes and reads over 16 MiB as I/O failures.
Read until the requested bound or actual EOF, including on seekable files
whose metadata reports zero bytes. Retry a descriptor-exhausted open once
after collection. Never replay a partially completed transfer. Linux
file-size limit errors follow the ordinary I/O failure path. Writes are
not atomic. Verification must never run an instruction.

Execution advances by encoded length except for taken branches, calls,
returns and error transfer. Calls resume at the next instruction on normal
completion. Validate arity, receiver, argument constraints and result
before committing a call result. Construction and initialization functions
are accessible only through construction operations. SUPER requires an
instance context. Static checks apply to known targets, dynamic checks
to late dispatch.

### Checked operations

New compilers set mask 0x08 for both versions. RANGE_CHECK, SEARCH_EQ and REPR
require this bit. Integer casts of decimal text truncate before range checks.
Floating casts parse floating text directly even when written without a point.
Constructors verify field initialization before returning. In 0.2 the bit
also allows reference parameters with exact class descriptors.
Without the bit, retain the original conversions and lazy field checks.

### Required dictionary pairs feature

In both 0.1 and 0.2, PAIRS requires feature bit 2 (mask 0x04). Reject
PAIRS when the bit is clear. The source must be a dictionary. The result
is a list of length twice the entry count. Each key is immediately followed
by its value. The compiler sets this bit only for programs with pair loops.
A discard skips the corresponding indexed read and still advances the cursor.

### Required recovery feature

For both 0.1 and 0.2, feature bit 1 (mask 0x02) selects
[recoverable runtime errors](../language/error-recovery.md). New builds set
it automatically. A fault in this set behaves like THROW at the failing
instruction, including across calls, callbacks and declared error effects.
With the bit clear these faults remain fatal even inside a handler. Reject
all unknown feature bits. Older readers reject images requiring recovery.

### Value and memory rules

Use the [language subset](../language/) for scalar operations, rendering,
collection behavior and type checks. Integer arithmetic uses checked int64,
or Uint64 with nonnegative inputs when unsigned arithmetic is required.
Division truncates toward zero, remainder follows the dividend. Handle
overflow, zero divisors and invalid conversions according to the recovery
feature. Never produce nonfinite numbers.
Branches require bool. Perform range checks on constrained writes,
including arguments, returns, fields and aliases. Untyped bindings may
change type. Reject uninitialized reads. Collections and instances copy
by value including nested state. Implementations may share backing storage
while preserving independent writes.

Only entry may freely create global bindings. Inside functions a bare
assignment is local. Lower explicit `global x = ...` to STORE_GLOBAL.
Global reads need no declaration. To change global object or collection
state in a function, operate on a local copy and explicitly write back.
Forbid global L operands on mutating operations, instance calls, REF and
RET_REF outside entry. A compiler may read a global into a local for
value use. Bytecode validation cannot reconstruct source spelling.

LINK_GLOBAL is entry-only. Its source must be an initialized local
(mode 0) with the same descriptor and mutability as the uninitialized
global. Both names share one managed cell. Publishing an alias preserves
its identity. STORE_GLOBAL still assigns a value and can replace an alias.
RESET of the local leaves the published cell alive.

BORROW_RECEIVER captures the current instance or class, including read-only
restrictions. Later argument evaluation can rebind the source slot without
changing this selection. BORROW_FIELD uses the same visibility rules as GET.
For either instruction the destination must
be a fresh mutable unconstrained slot. Keep the field instance alive in
that slot, preserving the receiver and field's read-only restrictions.
Calls mutate the original instance, including writes before an exception.
For a nested store, borrow the path before evaluating the right side and
apply SET only to the final field. GET and ordinary assignment still copy
by value.

PUT and APPEND retain their existing behavior on aliases for compatibility.
The compiler lowers ordinary collection updates to a value temporary, then
assigns the result back to the named binding. PUT_REF and APPEND_REF require
an alias and check its permissions before updating the target. Recompile
older images from source to recover the distinction between plain and
explicit indexed writes. Older images did not encode the source marker.

REF requires an uninitialized unconstrained destination and initialized
source. REBIND_REF requires an initialized, mutable, unconstrained
destination. It preserves the destination cell so existing references
follow the new binding. Cyclic references raise an error. Ordinary reads through
aliases yield values. WRITE requires an alias and respects target and
alias immutability. Ordinary assignment replaces the local binding's
contents without writing through an alias. RET_REF requires an unconstrained
result. A call stores a returned reference in an unconstrained binding
for direct capture. Use MOV through a temporary for value contexts.
RESET detaches the old cell without modifying escaped references.
It cannot reset the receiver. Receiver storage cannot escape by reference.

Use nonmoving mark-and-sweep collection. Trace globals, active frames,
pending arguments, results, exceptions, constructor state and runtime
handles, including transitively reachable cells and container contents.
Root temporary values across every allocating operation. A returned
reference keeps its cell alive after frame exit. Reclaim unreachable cycles.
No pointer value is observable in a file.

### Exception transfer

`Handler = functionID, start, end, target, errorType, destinationSlot`.
PCs are function-relative. Require a nonempty half-open interval
`[start,end)` bounded by instruction starts or the function end for end.
Target must be outside that interval. Error type is 18 (catch all) or
a named error descriptor. Destination is a mutable unconstrained local.

THROW accepts an error or wraps a string in Error. Search containing
handlers in table order, innermost first as emitted by the compiler,
then source catch order. Match exact names or catch all. On match write
the original error into a fresh destination binding and branch to target.
A previously promoted catch cell remains unchanged. Rethrow
preserves identity and type. GET exposes `type` and `message` as strings.
Without a match check the escaping effect, unwind and repeat at the
caller’s call instruction. Effect violations are fatal. Report uncaught
errors with the original trace, innermost frame first. Preserve the
original sites when the same caught error is thrown again. PANIC and
VM faults bypass all handlers and report the current call chain.

## Verification and diagnostics

Before top-level execution, even for unreachable functions, a loader must

1. Check version, lengths, directory, counts and all ranges with checked
   arithmetic before allocation. Enforce documented size and nesting limits.
2. Resolve every name, type, owner, flag, ID and range. Reject malformed
   UTF-8, duplicate definitions and inconsistent class membership.
3. Decode each function exactly. Mark instruction boundaries. Check operand
   modes, slot ranges, argument windows, known arities, service IDs,
   descriptor restrictions, handler ranges and branch targets.
4. Build normal and exceptional control flow. Reject reachable fallthrough
   past code, incompatible returns and known uses of NONE results.
   At joins intersect definitely initialized slots to a fixed point.
   RESET clears a slot, successful writes initialize it. Exceptional
   edges from throws and potentially throwing calls or construction use
   pre-result state plus the catch destination. Reject reachable reads
   lacking definite initialization, including argument windows.
5. Reject statically impossible operations. Retain runtime checks for
   dynamic types, global initialization, permissions and resource limits.
   Verify optional debug data when present. Never execute a partial image.

Report a failure category and byte offset where available, plus function
and PC when known. Verification provides structural checks only. Running
downloaded code still requires a trust decision. Signing, key policy and
restricted execution are future work.

`Debug = vector(File), vector(Location), vector(Symbol)`.
`File = path, source` uses string constant IDs with ABSENT allowed for
source. `Location = functionID, pc, fileID, line, column` uses one-based
lines and UTF-8 byte columns. Sort strictly by function and instruction
PC. Use the nearest preceding mapping in that function. A Symbol is
`functionID, slotID, start, end, name` with half-open instruction ranges
as for handlers. Disallow overlapping ranges for the same slot.
Without mappings report function name and PC for each frame.

Emit debug mappings and symbols by default with project-relative paths.
The single-file compiler uses its working directory as the project root.
Resolve input paths before removing this prefix. For files outside the
root, use the input basename. `--absolute-paths` stores the resolved
absolute path. Absolute paths and embedded source require opt-in. `--embed-source` includes
source, `--no-source-map` omits locations and files, `--strip` removes
DEBUG and debug-only constants. Reject `--strip` with `--no-source-map`
and either of these with `--embed-source` or `--absolute-paths`.
`--release` controls optimization independently. The C compiler lowers
signed integer literals that fit i32 to mode 3 operands, avoiding a
separate pool entry. Repeated builds with the same
inputs, compiler and options must be byte-identical. Exclude timestamps,
host addresses and unordered traversal effects.

## Worked image — print(42)

A stripped image has header fields `BBVM, 0, 1, 0, 7, 32, 0, 298`.
Its seven directory entries all set flags to 1.

| ID | Offset | Length | Payload |
|---:|---:|---:|---|
| 1 | 200 | 16 | count 1, tag 15, length 7, ASCII `<entry>` |
| 2 | 216 | 4 | count 0 |
| 3 | 220 | 4 | count 0 |
| 4 | 224 | 44 | count 1, record below |
| 5 | 268 | 4 | count 0 |
| 6 | 272 | 22 | bytes below |
| 7 | 294 | 4 | count 0 |

The function fields in order are `0, ABSENT, 0, 0, 1, NONE, 0, 0, 22`
followed by one Slot `0, 0`. Offsets on the left below are decimal PCs.

```text
 0   11 0c 00 00 00 00 2a 00 00 00   MOV @0, #42
10   c0 00 00 00 00 00 00 00 01 00   SERVICE 0, @0, 1
20   01 00                           RET_NONE
```

The second operand of MOV uses mode 3 shifted left two bits.
Expected stdout is `34 32 0a` in hex. Changing byte 273 to `0d` makes
the destination a global, which must fail verification before any output.

## Reading a BBA listing

`bluebird disasm main.bbc` emits a deterministic text listing to stdout.
Use `-o main.bba` to save it. The [worked listing](../../tests/bytecode/print.bba)
comes from the 298-byte image above. Listings are for reading and debugging.
Assembly input and exact binary reconstruction remain future work.

- `.bbvm` and `.entry` identify the format and initial function. Constants
  are typed. Quoted data escapes quotes, backslashes, line breaks and tabs.
  Other nonprintable or non-ASCII bytes use `\xHH`.
- `.type`, `.class`, `.field`, `.method`, `.global` and `.function`
  describe declarations. `fnN`, `classN` and `typeN` identify functions,
  classes and named type descriptors. Unconstrained slots default to
  mutable `any`. A `.slot` records additional constraints.
- Instructions list destinations first. `_` discards a call result.
  `@N`, `$N`, `%N` and `#N` follow the mode table. A local reference
  source uses `&N`. Members use a string constant ID. Argument windows
  list the first slot and argument count separately.
- Labels such as `:L40` use function-relative byte offsets. A semicolon
  introduces a comment. Each instruction includes its decimal PC.
  `.catch` gives a protected interval, error descriptor, target and slot.
- Debug images include `.file`, `.loc` and `.symbol` records. Locations
  list function, PC, file, line and column. Symbols give function, slot,
  live interval and name. Stripped images omit these records.

## Tooling and conformance plan

The C toolchain supports direct execution, build, verification and both
image runners, inspection and disassembly.

- `bluebird main.bb` and `bluebird run main.bb` compile and run in memory.
  `bluebird check main.bb` compiles and verifies source in memory without
  running it. `run` and `check` also accept saved `.bbc` images.
  Use `check --no-native` to disable native loading. For saved images, `check --module-root DIR` accepts a package directory. Structural checks skip provider loading and initialization, so they cannot confirm availability or ABI compatibility.
- `bluebird build main.bb -o main.bbc` writes a portable image.
  `bluebird main.bbc` and standalone `bbvm main.bbc` use the same C
  loader, verifier and runtime. The standalone runner needs no compiler.
- `bluebird verify main.bbc` checks the image without execution.
  `bluebird inspect main.bbc` reports metadata. `bluebird disasm main.bbc`
  emits readable `.bba` with destination first, `:label` for targets
  and `&0` as shorthand for a reference to slot 0 in reference operations.
  A writable assembler and `.bbd` sidecar symbols are later milestones.

Before implementing each layer, add golden files and rejection tests.
Cover truncation at every boundary, overflowing lengths, bad modes,
branches into operands, uninitialized join paths, malformed handlers,
NONE misuse, recursion, escaping references and GC under allocation pressure.
Compare stdout, status and diagnostics across direct execution and both
file runners in fresh processes without source. Exercise debug and stripped
builds, deterministic rebuilds and identical images on Linux x86-64 and
ARM64. Run conformance and sanitizers before considering master promotion.

Future profiles may add `.bbl` libraries, imports and exports, opaque C
extension handles and inspectable ZIP-based `.bbpkg` bundles with TOML
manifests. Support separate dependencies and bundled distribution.
A package manager may resolve logical dependencies using registry or URL
metadata and record a lockfile. The VM must never silently fetch code.
Keep the compiler front end shared with the future native backend.
These extensions have no assigned wire representation in 0.1. The
[proposed 0.2 profile](../extensions/bytecode.md) specifies callable values
and native dependencies separately.

### Native module limit

A saved image can declare at most 128 native modules. The image reader and both launchers use this limit. The entry function runs only as the image entry point. It cannot be called as an ordinary function.

## Reader and execution costs

The verifier indexes exception handlers per function in declaration order.
Definite initialization and reference freshness use one working bitset pair
and snapshots at the function entry, jump targets and handler destinations.
Straight-line code therefore needs one snapshot per function. Statically
incompatible operand families fail verification. Dynamic operands and
value-dependent conditions such as narrowing remain runtime checks.

`bluebird inspect` reports decoded functions and cache bytes, including
cached constants. The optional 16 MiB cache is separate from the image
and verification budgets. Execution falls back to decoding uncached functions.
