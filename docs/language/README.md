# BlueBird language reference

[Documentation](../README.md) · [Built-ins](../builtins/README.md) · [Standard library](../stdlib/README.md)

[Types and syntax](#executable-subset) · [Functions](#functions-and-arguments) · [Modules](#local-modules) · [Operators](#operators-and-collections) · [References](#references-across-scopes) · [Exceptions](#guards-and-exceptions) · [Classes](#classes-and-methods)

## Executable subset

All 12 top-level files in [examples](../../bluebird/examples/) run in the CLI. Examples 06 and 07 intentionally fail on their final statements.

- Use one statement per line or separate statements with semicolons.
  Indent each line with spaces or tabs, without mixing them on one line. A tab counts as four spaces.
  A single # or a ruler of four or more hashes starts a line comment. Paired `###` delimit block comments.
  Tabs count as four spaces. Whitespace following a leading inline block
  comment does not add to the indentation before the comment.
  A trailing binary operator or assignment sign continues the expression
  on the next line. Put the operator on the first line of a continuation.
- Boolean literals `true` and `false` cannot be binding names. Visibility
  modifiers apply to functions and class members, never local variables.
- Assignments create mutable bindings. Use mut for clarity or imut to
  prohibit rebinding. Unannotated bindings can change type. An annotation
  fixes the type and every write must satisfy it. No implicit conversions.
- Names and numeric tokens are limited to 127 bytes. String literals and interpolated text segments use source-sized storage.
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
  Numeric string casts accept leading ASCII whitespace, an optional sign,
  and decimal digits with an optional decimal point and exponent. At least
  one digit is required before the exponent. An exponent begins with
  `e` or `E`, optionally followed by a sign, then one or more digits.
  For example, `.25`, `1.` and `-1.2e3` are valid strings.
  In source literals, use `0.25` and `1.0`. Integer casts from decimal text
  truncate the exact decimal toward zero before checking the target range.
  For example, `int64("0.99999999999999999")` yields zero. An explicit
  intermediate floating cast can round the value before truncation. Base prefixes,
  separators, trailing whitespace and nonfinite values are rejected.
  See [numeric examples](../../tests/integration/numbers.bb).
- Assignment copies the current value. Use r = ref x to alias a binding,
  print(r) to read it and @r = 3 to write through it. Plain r = 3
  replaces the alias. Typed bindings cannot hold references yet.
- At the start of a single-target assignment, integers may group digits
  in threes, as in `x = 2,147,483,647`, `x = -1,000` or
  `global x = 1,000`. In a return expression use `1000` without commas. Commas still separate arguments,
  list elements and values in parallel assignments.
- Two-target assignment evaluates both expressions before storing.
  print accepts comma-separated expressions and separates results with spaces.
- for i in start..end evaluates both bounds once from left to right and excludes end.
  Both bounds must be integers, even for an empty range. The check happens
  before the first iteration.
  Parentheses and iterator annotations are optional. For example,
  `for (i: Uint64 in 1..n)` checks each iteration value against the annotation.
  Each loop chooses braces or indentation independently. A brace must
  close with a brace. See tests/integration/mixed.bb.

The parser accepts up to 128 nested expression calls, including the outer
expression. The resolver separately limits the expression tree to 256 levels,
including left-associated operators. Split larger expressions into assignments.

### Branches and loops

`if`, `elif` and `else` accept the same blocks as loops. Conditions require
`bool`. The expression `a if condition else b` evaluates only the selected
branch. Use `continue` to skip a turn and `break` to stop the innermost loop.

```bluebird
imut limit: int32 = 6
total = 0
for n in 0..limit {
    if n % 2 == 0
        continue
    total = total + n
}
print(total)
```

**Output**

```text
9
```

## Functions and arguments

- Top-level functions use fn with optional parameter lists and optional
  parameter and result types. Calls require parentheses. Declare functions
  before use. Direct recursion works. Functions can read previously
  declared top-level variables. A bare assignment inside a function
  creates or updates a local. Use `global x = expression` to update an
  existing mutable top-level binding. To update global collection or
  instance state, modify a copy and write it back explicitly.
  Arguments and results normally pass by value.
- A zero-argument free function named `main` runs after top-level code.
  The entry file reserves this name for automatic execution. A `main` with parameters is a compile error.
  An explicit call also runs at its written location.
- A bare return or fallthrough produces no value. A function declared
  -> none cannot return a value. A typed result must be present on the
  executed path. A statement call discards any result.

For a reference parameter, pass an alias or use inline `inc(ref x)`.
Class reference parameters require an exact declared class match, including
when a derived instance could otherwise be passed by value.
Pass a reference to a mutable binding
of the exact declared type. Every alias along the reference chain must
also be mutable. An untyped target or different width fails the
call. Ordinary arguments capture their value when evaluated. A parameter such as
`x: ref int32` requires a reference. Write through it with `@x`. If a later
argument changes the target, a reference observes that change while an
earlier value argument keeps its original value.

```bluebird
fn increment(x: ref int32)
    @x = x + 1

score: int32 = 4
alias = ref score
increment(alias)
print(score)
```

**Output**

```text
5
```

See [recursive Fibonacci and nested calls](../../tests/integration/functions.bb).

## Named functions as values

Use a visible free function's name without parentheses to get its value.
Pass it as an argument, store it in a collection or return it from another
function. The [runnable example](../../bluebird/examples/functions/apply.bb)
also calls a function retrieved from a dictionary.

```bluebird
fn twice(n: int32) -> int32
    return n * 2

fn apply(operation: callable, value: int32) -> int32
    return operation(value)

operation = twice
print(apply(operation, 21))  # 42
```

**Output**

```text
42
```

A `callable` binding accepts named free functions, including visible imports
and standard library functions such as `gcd`. It carries no fixed signature.
The target retains its own parameter checks, result contract, error behavior
and reference-return semantics. A local binding shadows a function name. Type conversions and `len` in call position always resolve to the builtin, even if a variable shares that spelling.
The callee is evaluated once before the arguments. Calls can chain, as in
`choose()(3)` or `operations[0](3)`. Calls used as statements discard results.

A callable cannot capture a receiver or local environment. Classes still
support construction through aliases. They do not satisfy a `callable`
annotation. Built-in syntax such as `print` and `len` has no function value.

## Local modules

Run `build/bluebird bluebird/examples/modules/main.bb` to print `25`.
The [entry file](../../bluebird/examples/modules/main.bb) selects one
function from [geometry.bb](../../bluebird/examples/modules/geometry.bb).

```bluebird
from geometry import distance_squared

print(distance_squared(3, 4))
```

**Output**

```text
25
```

Place imports before other statements, one per line. Use
`from std.math import gcd as divisor` to choose a local name for an export.
An alias is local to the importing module and can be used as a function value.
Aliases cannot collide with another import. Each module name is
an identifier. The compiler looks for a sibling file with that name and a
`.bb` extension, independent of the working directory. No package search
or network lookup occurs.

Except for the [explicit helpers](../stdlib/README.md), calls to public [standard library](../../bluebird/std/) functions resolve
automatically in the entry file and local modules. For example,
`print(gcd(54, 24))` prints `6`. Local function and class declarations
reserve their names throughout the file, so calling them before declaration
still fails. Explicit imports also override the defaults. You may still
write `from std.math import gcd` to make the dependency explicit. A bare
function value such as `callback = gcd` requires that explicit import.

- Use `pub fn` to export a function. Plain `fn` and `priv fn` are file-local.
  Import each desired name explicitly. Imports are private to the importing
  file and cannot be re-exported. Duplicate imports and colliding function
  or class declarations are errors. Ordinary local bindings still take
  precedence in expressions.
- Imported files support imports and function declarations only. Declare
  local helpers before use. Only the entry file runs top-level statements
  and automatically invokes its own `main`.
- The compiler checks every dependency, including unused function bodies.
  Shared files compile once. Missing files, cycles and unavailable exports
  fail at compile time. A program can include up to 128 files counting the entry.
- `check`, direct execution and `build` use the same loader. A built `.bbc`
  includes all functions and runs without the sources. Debug maps preserve
  file locations. `--embed-source` includes the text of every dependency.

## Native resources

A C extension can return an opaque `resource`. You can annotate a binding
with `resource`, pass it to a function or store it in a collection. Copies
share the same underlying object. Use the provider's close function when
finished. Closing one copy closes all copies. The provider defines the
available operations and errors for a closed resource. This type is separate
from the built-in file handles returned by `open`.

See [the SDK example](../extensions/sdk.md#provider-owned-resources).

## Operators and collections

Equality (`==` and `!=`) compares scalar values of the same type. Signed and unsigned integers compare by mathematical value. Ordering
(`<`, `<=`, `>`, `>=`) accepts integer and floating-point operands together;
an integer is compared exactly even beyond the precision of a double.
Negating an unsigned integer produces a signed integer when it fits.
List, string and byte indices accept nonnegative signed or unsigned integers.

When a list or dictionary is nested 128 levels deep, formatting replaces
the remaining subtree with `[...]` or `{...}`. This affects only the display.
To edit an object held in a collection, assign the element to a local,
change that copy and assign it back. A field assignment or standalone
method call directly on the indexed temporary is rejected. Two strings order lexicographically by byte value. Parentheses group expressions.

From highest to lowest precedence, use indexing, unary `+` / `-` / `!`,
`*` / `/` / `%`, addition and subtraction, comparisons, `not`, `and`, then
`or`. Boolean operators require booleans. Both `and` and `or` short-circuit.
Integer division truncates toward zero. Remainders follow the dividend.
Division and remainder by zero throw `ZeroDivisionError`. Arithmetic overflow throws `OverflowError`.

Strings concatenate with `+`. Single and double quotes support escaped
quotes, backslashes, tabs, carriage returns and newlines. Prefix a string
with `f` to interpolate expressions. Double braces print literal braces.

[Bytes](../builtins/README.md#bytes) are immutable sequences. Indexing from
zero and iteration give integers from 0 through 255. Use `+` to concatenate
two sequences and `==` or `!=` to compare their contents. To edit one,
convert to a list, change the list, then convert back to bytes.

Lists can mix types. Index from zero. Out-of-bounds list, string and byte
reads and list writes throw `IndexError`. Dictionaries use unique string keys.
A missing key on read or a duplicate key during construction throws
`KeyError`. Assigning a new key inserts it.

```bluebird
d = {"count": 0}
try { print(d["name"]) }
catch e: KeyError { print("no name") }
print(d["count"])
```

**Output**

```text
no name
0
```

`len` counts bytes in strings and byte sequences, list elements or dictionary entries. Update a
single index or key on a mutable binding. Updating a copy leaves the original
unchanged. An ordinary indexed assignment or `append(r, value)` replaces
the named binding with the updated collection. If `r` is an alias, this
detaches it and leaves its old target unchanged. Use `@r[index] = value`
or `append(@r, value)` to update the target. Both explicit forms require
a reference and respect immutability along the entire reference chain.

```bluebird
items = [1]
r = ref items
append(@r, 2)
r[0] = 9
print(items, r)  # [1, 2] [9, 2]
```

**Output**

```text
[1, 2] [9, 2]
```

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

**Output**

```text
total: 9
```

A single iterator visits list elements or dictionary keys in insertion order.
Two iterators visit dictionary keys and values together. The dictionary
expression runs once. The loop takes a snapshot of the pairs before the
first iteration, so replacing a value or inserting a key during the loop
does not change the remaining pairs.

```bluebird
d = {"some": "dict"}
for key, value in d
    print(key, value)
for _, value in d
    print(value)
for key, _ in d
    print(key)
```

**Output**

```text
some dict
dict
some
```

In a pair, `_` discards that position without binding a name or hiding an
outer `_`. Both positions may be discarded. Named iterators must be distinct
and can each have a type annotation, as in `for k: string, v: int64 in d`.
A discard cannot have an annotation. A single `for _ in d` retains its
original meaning and binds the key to `_`.

A while loop checks a boolean condition before each
iteration. Use break and continue to exit or advance the innermost loop.
Each range, list or dictionary iteration creates a fresh iterator binding.
A reference to the first iteration keeps that binding when the loop advances.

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

**Output**

```text
2
```

## Guards and exceptions

A try statement cannot repeat a typed catch. A nested try may handle the same type.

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

**Output**

```text
expected a positive number
```

Without `else`, a guard runs its block when the condition is true.
Adding `else` makes it run when the condition is false. Parentheses,
braces and indentation do not change which case runs. Execution continues
after the guard unless the block explicitly transfers control.

```bluebird
fn describe(n)
    guard n > 0
        print("positive")
    guard (n > 0) else { print("zero or negative") }
    print("done")

describe(1)
describe(0)
```

**Output**

```text
positive
done
zero or negative
done
```

Use names beginning with a capital letter and ending in `Error` for
error types. Construct an error with one string argument. Its read-only
fields are `.type` and `.message`. Printing an error displays its message.

```bluebird
try
    throw InputError("empty name")
catch err: InputError
    print(err.message)
catch other
    print(other.type)
```

**Output**

```text
empty name
```

Each entry into a catch clause creates a fresh binding. An escaped reference
keeps the original error and trace even when the same handler runs again.

Handlers are tested in order. A typed catch matches the exact name.
An untyped catch or `catch err: Error` matches any error. An unmatched
throw propagates to the next enclosing handler, including across calls.
Throwing a plain string wraps it in `Error`. Rethrowing the caught
value preserves its type. A function annotated with `| !InputError`
can handle other errors locally. If a different error escapes, the VM
reports a contract violation. Omit the annotation or use `| !Error`
to permit any error.

`panic` always terminates execution, even inside a matching try block.
See [recoverable runtime errors](error-recovery.md) for the five named
errors raised by new builds. Rebuild older bytecode to opt in. Other VM
diagnostics remain fatal. Error types currently carry one
message and support no custom fields or error subclass hierarchy.

## Classes and methods

```bluebird
class Counter
    priv count: int32 = 0
    init(start) { this.count = start }
    fn step
        this.count = this.count + 1
        return this.count
    fn description { return "counter" }

print(Counter.description())
c = Counter(4)
print(c.step())
```

**Output**

```text
counter
5
```

Construction checks that every declared field has a value before publishing
the instance, including after a bare return. Base constructors check their
own fields. A missing field is a fatal constructor error.

Use the reserved keyword `init` directly inside a class. Omit parentheses for a zero-argument constructor or write `init()`. A constructor can use a bare `return`, but cannot return a value. Constructors run through the class call and cannot be called as ordinary methods.

Declare a class before using it. Each construction evaluates field defaults,
then calls `init` if present. Calling the class produces the instance.
A class without a constructor accepts zero arguments. A constructor can
also introduce fields by assigning to `this.name`. Names are public unless
marked `priv`. Private access is restricted to the declaring class.

Methods using `this` or `super` require an instance. Other methods can
be called on either the class or an instance. A call on a class alias
works the same way. Ordinary assignment copies an instance, including
its base state. Use `r = ref c` to share the binding. A method that
writes to an immutable receiver fails at the write.

A method selects its receiver before evaluating arguments. Reassigning
the variable in an argument cannot redirect the call. Nested field
assignments select the containing instance before evaluating the right
side, then update only the named field. Other changes made during
evaluation remain visible, including those made before a throw.

### Inheritance

Use `super(Base, arg)` inside the constructor to initialize one previously
declared base class. Omit the comma and argument for a zero-argument
base constructor. Each successful construction must initialize the base
exactly once. A subclass method with the same name overrides the base
method. Lookup starts at the receiver and falls back to its base.
An inherited method runs with the base object as its receiver, so calls
through `this` inside that method start lookup on the base object.
`super(Base).method()` selects the base implementation and its own field
state. A parameter annotated with the base class accepts a subclass.

See [the original inheritance example](../../bluebird/examples/08_inheritance_override.bb)
and [the class integration test](../../tests/integration/classes.bb).

## Compilation and execution limits

A frame supports 4,096 slots including parameters, the receiver and
temporaries. Disjoint lexical scopes can reuse untyped mutable locals;
typed bindings and address-taken values keep dedicated slots. The compiler
allows up to 4,096 classes, 4,096 fields and 4,096 methods per program,
subject to the bytecode size and descriptor limits.

The VM counts the entry frame toward the 4,096-frame stack limit.
Exceeding the limit is a fatal `call stack overflow`. Use an explicit stack
for traversal that can exceed this depth. The trace shows both ends of
a deep call sequence and the number of omitted frames.
