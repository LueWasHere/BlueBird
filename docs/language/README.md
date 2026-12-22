# BlueBird language notes

## Executable subset

Run examples 00 through 06 with the CLI. Example 06 intentionally fails.
The other numbered examples are design sketches.

- Use one statement per line or separate statements with semicolons.
  A single # starts a line comment. Tabs count as four spaces.
- Assignments create mutable bindings. Use mut for clarity or imut to
  prohibit rebinding. Unannotated bindings can change type. An annotation
  fixes the type and every write must satisfy it. No implicit conversions.
- Values include booleans, single- or double-quoted strings with escapes,
  and decimal integers. Integer arithmetic is checked for overflow.
  Use int8, int16, int32, int64 or their Uint counterparts. Smaller widths
  are checked on binding and conversion. Default arithmetic is signed 64-bit.
  Uint64 supports 0 through 18446744073709551615. Its arithmetic requires
  nonnegative integer operands. Use float32, float64, Ufloat32 or Ufloat64
  for finite decimals. Unsigned floats reject negative values. Float32
  rounds on binding. Integer and floating arithmetic require explicit
  conversions between families, e.g. `float64(4) / 2.0`. Converting a
  float to an integer truncates toward zero. A char is a one-byte string.
  See [numeric examples](../../tests/integration/numbers.bb).
- Assignment copies the current value. Use r = ref x to alias a binding,
  print(r) to read it and @r = 3 to write through it. Plain r = 3
  replaces the alias. Typed bindings cannot hold references yet.
- Two-target assignment evaluates both expressions before storing.
  print accepts comma-separated expressions and separates results with spaces.
- for i in start..end evaluates both bounds once and excludes end.
  Each loop chooses braces or indentation independently. A brace must
  close with a brace. See tests/integration/mixed.bb.

- Top-level functions use fn with optional parameter lists and optional
  parameter and result types. Calls require parentheses. Declare functions
  before use. Direct recursion works. Function locals are isolated from
  top-level variables. Arguments and results normally pass by value.
- A bare return or fallthrough produces no value. A function declared
  -> none cannot return a value. A typed result must be present on the
  executed path. A statement call discards any result.
- if, elif and else accept the same blocks as loops. Conditions require
  bool. Equality (== and !=) compares scalar values of the same type. Ordering
  (<, <=, >, >=) compares numbers. Addition and subtraction bind more
  tightly than comparison. Parentheses group expressions.

See [recursive Fibonacci and nested calls](../../tests/integration/functions.bb).

## Operators and collections

From highest to lowest precedence, use indexing, unary `+` / `-` / `!`,
`*` / `/` / `%`, addition and subtraction, comparisons, `not`, `and`, then
`or`. Boolean operators require booleans. Both `and` and `or` short-circuit.
Integer division truncates toward zero. Remainders follow the dividend.
Division by zero and arithmetic overflow terminate execution.

Strings concatenate with `+`. Single and double quotes support escaped
quotes, backslashes, tabs, carriage returns and newlines. Prefix a string
with `f` to interpolate expressions. Double braces print literal braces.

Lists can mix types. Index from zero. Dictionaries use unique string keys.
`len` counts string bytes, list elements or dictionary entries. Update a
single index or key on a mutable binding. Updating a copy leaves the original
unchanged. Use `@alias[index] = value` for a write through a reference.

```bluebird
items = [1, 2]
append(items, 3)
items[0] = 4
counts: dict = {"total": 0}
for item in items
    counts["total"] = counts["total"] + item
for key in counts
    print(f"{key}: {counts[key]}")
```

Collection loops visit a snapshot of the list or dictionary keys in
insertion order. A while loop checks a boolean condition before each
iteration. Use break and continue to exit or advance the innermost loop.

## References across scopes

A direct assignment captures a reference returned from an unannotated
function. Other expressions read its value. The original binding retains
its type and immutability checks even after its frame exits.

```bluebird
fn make(n)
    local: int32 = n
    return ref local

r = make(1)
@r = 2
print(r)
```

## Guards and exceptions

```bluebird
fn require_positive(n: int32) -> int32 | !ValueError
    guard n > 0 else
        throw ValueError("expected a positive number")
    return n

try
    print(require_positive(0))
catch reason
    print(reason)
```

`guard condition else` runs its block when false. The alternative
`guard (condition) { ... }` runs its block when true, matching the two
README examples. Neither form implicitly exits the function.

`throw` delivers a string to the nearest active catch, including across
function calls. The catch variable is local to the handler. A handler
can throw again. `panic` always terminates execution. Ordinary VM
diagnostics remain fatal. `ValueError(message)` is shorthand for a string
payload in panic and throw statements. The optional `| !ValueError`
annotation is accepted but does not yet enforce a typed effect.

Classes, inheritance and typed exception enforcement remain future work.

Use the suffix `Error` for all error types. The keyword at the call site selects whether the error can be caught.
