# Extension ABIs 0.1 through 0.3

[Module contract](README.md) · [Image format](bytecode.md)

This draft defines the boundary shared by BBVM and the future native
runtime. Target C17 with the platform C calling convention. Extensions
include `<bluebird.h>` and link without private runtime symbols. C++ clients
must expose C linkage and contain all C++ exceptions inside the extension.

## Registration

One exported symbol per dynamic provider. Static providers register an
equivalent function pointer under a logical module name.

```c
typedef uint32_t BBStatus;
typedef struct BBContext BBContext;
typedef struct BBApi BBApi;
typedef struct BBModule BBModule;
typedef BBStatus (*BBFunction)(BBContext *);
typedef BBStatus (*BBInit)(const BBApi *, BBModule *);

/* Export the initializer selected by the manifest. */
BBStatus bb_module_init_v1(const BBApi *api, BBModule *module);
BBStatus bb_module_init_v2(const BBApiV2 *api, BBModule *module);
BBStatus bb_module_init_v3(const BBApiV3 *api, BBModule *module);
```

The symbol suffix identifies the registration protocol. Language, BBVM,
module version, SDK API and runtime ABI are separate versions. Provider and
host use the target's natural C alignment, fixed-width integers for status,
version and flags, and `size_t` for host buffer lengths. Do not pass C enums,
variadic arguments, bitfields, packed structs or VM layouts across the ABI.

The host supplies a read-only function table starting with
`uint32_t abi_major, abi_minor, struct_size, flags` in order. Flags are zero.
Check this prefix before reading later fields. During 0.x require exact
major and minor and at least the required table size. From 1.0 allow newer
minor hosts with a compatible prefix. Append fields only within a stable
major. The [layout header](../../include/bluebird_abi.h) checks sizes and offsets on both supported targets.

The 256-byte `BBApi` for 0.1 remains unchanged. The 280-byte `BBApiV2`
for 0.2 embeds `BBApi base` at offset zero with minor 2 and the full size,
then appends `resource_adopt`, `resource_borrow` and `resource_close` at offsets
256, 264 and 272 on both supported targets. Check `bb_compatible_v2` on the
outer table, then use `api->base` for common calls. The legacy compatibility
check deliberately rejects this prefix. The [resource contract](runtime.md#native-resource-lifetime)
applies equally to static and dynamic providers.

ABI 0.3 embeds the resource API at offset zero in the 296-byte `BBApiV3`.
Check `bb_compatible_v3` on the outer table. Use `api->base` for resource
operations and `api->base.base` for common calls. The packed bytes functions
are at offsets 280 and 288 on both Linux targets.

The module builder is opaque and valid only during initialization. The
provider declares its name, version, functions with canonical signatures,
per-runtime state and optional shutdown hook through the table. The host
copies metadata and rejects duplicates. Initialization succeeds only with
BB_OK and complete registration. Roll back failed initialization, release
roots and dispose initialized providers in reverse order. Initialization
cannot call user code. Register once per runtime, allow separate runtime
instances, and unload only after active calls, cleanup and shutdown finish.

A signature includes ordered parameter names, type and value/reference
mode, result and allowed throw descriptor. Compare logical type names across
modules. Numeric image IDs are local. The [SDK](sdk.md) generates registrations
from `.bbi` to avoid hand-maintained duplication. Type-check the actual call
even after registration succeeds.

## Call lifecycle

1. Resolve the provider, validate the argument count and enforce the
   signature with the same checked conversions as BlueBird. Create a native
   frame with a fresh context, rooted arguments, result and pending error.
2. Enter the extension on the runtime's owning thread. Its private state
   belongs to this runtime. A nested callback gets a new context. Suspend
   the caller and keep its roots visible.
3. On return validate status, effect and result before copying the result
   into the caller or discarding it. Release the frame's temporary roots on
   every path. A discarded return still must satisfy its declared type.

| Status | Required state | Action |
|---|---|---|
| 0 BB_OK | Exactly one result or explicit completion without a value | Validate against the return descriptor |
| 1 BB_THROW | One pending error, no result | Check the effect and propagate to a matching BlueBird handler |
| 2 BB_PANIC | Fatal diagnostic, no result | Permit cleanup only, then terminate execution without handlers |

Reject unknown status, double completion, undeclared throws and missing or
conflicting results as fatal contract violations. `none` is a return
descriptor only. SDK functions report status with typed out-parameters.
A convenience macro can return early only where no C cleanup is owed.

An unrestricted throw can raise a named error even when the caller uses
only a generic `Error` handler. The VM preserves its type name and message
through rethrows. Runtime-only names begin with an ASCII uppercase letter,
contain only ASCII letters, digits and underscores, end in `Error` and fit
in 127 bytes. Each image can intern up to 4096 distinct runtime-only names.
This does not add descriptors to the bytecode or expand declared effects.

A callback throw returns BB_THROW with the original rooted error and trace.
The C caller can release resources and propagate it. A panic is sticky.
Cleanup and status propagation remain permitted. No new callback may run
after panic. Put an internal error boundary around VM operations entered
from C. Never jump over extension frames with `longjmp`. Native crashes and
undefined behavior are outside the language exception model.

## Synchronous callbacks

The last entry in the experimental ABI 0.1 table is

```c
BBStatus (*call)(BBContext *ctx, BBHandle function,
                 const BBHandle *args, size_t count, BBHandle *out);
```

Check `bb_compatible` for ABI 0.1 or `bb_compatible_v2` for ABI 0.2.
This checks the table size before the provider accesses the appended field.
Call only from an active, VM-dispatched native function on the owner thread.
The VM validates handles, arity, argument types and reference modes. Pass
`NULL` for the argument array only when the count is zero. The array remains
owned by the caller. Pass a reference handle directly to preserve its cell.

- On `BB_OK`, a non-null output receives a rooted local handle. Pass a null
  output for a procedure or to discard a result. Capturing a missing value
  is a contract failure.
- On `BB_THROW`, the original error and trace are pending on the native
  context. Release resources and return the status. The VM checks the
  provider's declared effect before unwinding into the caller's handlers.
- On `BB_PANIC`, release resources and return the status. Another callback
  cannot run. Returning success cannot clear the panic.

Suspended handles remain rooted but are inaccessible to nested providers.
A nested provider uses its own context. The VM counts native transitions
toward its 4096-frame limit and additionally limits active native frames to
64 because each transition consumes host stack. The runtime can bound its
own nesting but cannot control stack use inside third-party C functions.

## Handles and types

Use opaque context-owned handle tokens. Validate owner, lifetime and
generation before lookup. Never expose a pointer into a VM slot, frame,
object or allocation arena. Never serialize a token. Detect stale handles
without dereferencing freed storage.

| Operation family | Contract |
|---|---|
| Argument and result | Zero-based indexed access, rooted temporaries and explicit value or no-value completion |
| Scalars | Checked fixed-width signed and unsigned access, finite floats, and booleans. Read chars through `view` as one byte. Preserve declared width constraints. |
| Strings | `view` borrows a const pointer plus byte length. Copy those bytes before the borrow expires if needed. Embedded zero bytes are valid. String construction copies bytes. |
| Collections | Use `length`, `get`, `put` and list `append` through handles. Dictionaries have no key iterator or membership query. Respect BlueBird copy and rebinding rules. |
| References | Read and write only through checked target bindings. Retain the binding itself for a persistent reference. |
| Lifetime | Retain a local into a runtime-owned persistent root, borrow into a live context, release exactly once. |
| Callables | Invoke a named callable with a handle array and count. Check the actual signature before dispatch. |
| Errors | Create a named error with a length-delimited message, propagate an existing error or request a fatal panic. |

Root temporary handles until their call exits. Borrowed string views are
valid through nested calls and collection while their original immutable
string is rooted in that context. Retaining a handle does not extend a
borrowed pointer's lifetime. Reborrow in a later context. Reclaim remaining
persistent roots during shutdown and diagnose leaks in debug builds.

The collector must trace every active native frame, pending value, callback
and persistent root. A nonmoving collector can still reclaim an unreachable
object. Workers may process C-owned copies independently, but only the
owning thread can use handles, invoke callbacks or interact with the runtime.
Reject a wrong-thread call before accessing runtime state.

## Source semantics

```bluebird
fn apply(operation: callable, value: int32) -> int32
    return operation(value)

fn twice(x: int32) -> int32
    return x + x

operation = twice
print(apply(operation, 21))
```

**Output**

```text
42
```

A bare visible free function name in value position denotes its callable.
Local bindings win. Calls through a callable check its concrete target at
runtime. Direct calls keep their existing checks. Only named free functions
and imported free functions participate initially. No implicit receiver
capture, closures, anonymous functions or lookup by string.

```bluebird
pub fn increment(value: ref int32) -> none
    @value = value + 1

x: int32 = 10
r = ref x
increment(r)
print(x)
```

**Output**

```text
11
```

Require an explicit reference argument for a reference parameter. Bind the
original writable cell with the exact declared target type. Reject a plain
value, immutable target, untyped target or width mismatch before invocation.
Forwarding preserves the cell. Reading sees its current value. Use explicit
write-through for updates. Ordinary value parameters continue to receive
values, including when the caller supplies a reference. C code must obey
these same rules. Reference arguments may survive a callback and collection.
