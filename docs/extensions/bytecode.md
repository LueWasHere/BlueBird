# BBVM 0.2 · callable and extension profile

Experimental delta to [BBVM 0.1](../bytecode/). All unchanged rules carry over.
A 0.2 reader accepts 0.1 with its original rules. Emit 0.1 for programs
using only existing features. Never reinterpret a reserved 0.1 encoding.
Use major 0, minor 2 and header features 0 for this profile.

## Records

Keep the existing little-endian widths, vectors, section ordering, size
limits and sentinel values. New sections are required (flag 1) in 0.2,
even when empty. Every field below is u32 unless marked. IDs are zero-based
indices into the corresponding vector. String fields are name constant IDs.

```text
 9 SIGNATURE = vector(Signature)
10 MODULE    = vector(Module)
11 EXTERNAL  = vector(External)

Signature = vector(Parameter), result, effect
Parameter = name, type, mode
Module    = name, version, abiMajor:u16, abiMinor:u16
External  = moduleID, name, signatureID
```

MODULE contains only native dependencies. Use the [manifest](README.md)
identity and exact version. No file paths, host addresses, library names,
function pointers or machine code. EXTERNAL lists every native function
of each linked provider. Require unique module names and unique names per
provider, valid IDs and at least one external per module. Order modules by
name bytes, externals by module ID then name bytes, signatures by first use
with identical records interned. Reject unused, duplicate or invalid
signatures. Require parameter names to be unique, arity to fit the slot
limit and all names to respect source identifier rules except version strings.

Descriptor 20 means callable in 0.2 image records. This wire value is
independent of internal VM tags. In particular, the original VM used 20
for BOX. Keep internal boxes distinct from callable values during decoding. Callables are runtime values, never
constants. Parameter mode 0 passes a value and 1 passes a writable reference.
For externals permit descriptors 1–17 and 20. ABI 0.2 and later also permit
descriptor 25 (`resource`) in results and value or reference parameters.
ABI 0.3 permits descriptor 26 (`bytes`) in results and value or reference
parameters. Allow NONE only for results. MODULE stores ABI 0.1 as 0x00010000 and
ABI 0.2 as 0x00020000 and ABI 0.3 as 0x00030000. Reject other encodings. Validate every EXTERNAL
against its own module, including when different modules share a signature.
Resource descriptors are valid on BlueBird slots, globals, fields and
function results in BBVM 0.2. Descriptors 21–24 remain reserved. Never
encode a resource payload, pointer or live handle as a constant. For effects use 0, 18 or a named error. For BlueBird
functions retain FUNC signatures and add bit 1 of parameter Slot.flags for
reference mode. Require an explicit supported parameter type and disallow
the immutable flag on a reference parameter. Reject this bit on nonparameter
slots, globals and fields. Reference parameters are aliases to target cells.

## Instructions

New opcodes use hex numbers. D, D?, S and args retain their original
mode packing and widths. Other operands are raw u32. The module range
remains reserved in 0.1.

| Hex | Mnemonic | Operands | Semantics |
|---|---|---|---|
| b0 | LOAD_FUNCTION | D kind id | Construct a named callable. Kind 0 selects a free FUNC, kind 1 an EXTERNAL. |
| b1 | CALL_INDIRECT | D? S args | Resolve a callable and dispatch by its actual signature. |
| b2 | CALL_EXTERNAL | D? externalID args | Invoke a statically named C function through the resolved provider. |
| b3 | PREP_ARG | D S | Snapshot a local or global argument binding into a fresh unconstrained local. |

PREP_ARG captures the argument value when the expression is evaluated.
For an explicit alias it also preserves the resolved target and its write
restrictions. Ordinary parameters use the captured value even when evaluating
a later argument changes the target. Reference parameters use the live target.
This applies to BlueBird and native calls, including calls that return references
used as arguments. Constant and immediate source modes are invalid. MOV
continues to read through aliases.

LOAD_FUNCTION rejects other kinds, entry points, class-owned functions and
invalid indices. The callable keeps its runtime target alive. Moves, argument
passing and collection preserve identity. This profile does not add callable
arithmetic, ordering or casts.

Verify destination modes, source bounds and definite initialization of
the callable and entire argument window before dispatch. Reject statically
known noncallables, invalid targets, known arity mismatches and value use
of a known NONE result. Check dynamic cases at runtime. Snapshot arguments
before writing any overlapping destination. Preserve explicit reference
cells through argument preparation for direct, external and indirect calls.
Validate reference mode against the selected signature before dereferencing
ordinary value parameters. Reject missing required references.

Both new call instructions can throw. Include their exceptional edges in
definite-initialization analysis. Initialize the destination only on normal
value return. Enforce depth limits across native callbacks. Include module,
symbol and source call site in traces even when there is no BlueBird body.

## Compatibility tests

Build independent accepted and malformed fixtures before implementing the
reader. Include bad section sizes, wrong versions, unsupported descriptors,
invalid reference flags, bad IDs, duplicate exports, unknown kinds, truncated
operands, invalid modes, uninitialized windows and handler paths. Keep
positive and negative 0.1 vectors unchanged. Exercise direct execution,
both image launchers, inspection and disassembly. Require deterministic
images on x86-64 and ARM64 with target selection deferred until launch.
