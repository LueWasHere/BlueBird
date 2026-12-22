# BlueBird language notes

## Executable subset

Run examples 00 through 06 with the CLI. Example 06 intentionally fails.
The other numbered examples are design sketches.

- Use one statement per line or separate statements with semicolons.
  A single # starts a line comment. Tabs count as four spaces.
- Assignments create mutable bindings. Use mut for clarity or imut to
  prohibit rebinding. Unannotated bindings can change type. An annotation
  fixes the type and every write must satisfy it. No implicit conversions.
- Values include booleans, single- or double-quoted strings without escapes,
  and decimal integers. Arithmetic supports checked addition and subtraction.
  Type names are bool, string, int32, int64, Uint8, Uint32 and Uint64.
  All integers currently use signed 64-bit storage, limiting Uint64 to
  0 through 9223372036854775807.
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
  top-level variables. Arguments and results pass by value.
- A bare return or fallthrough produces no value. A function declared
  -> none cannot return a value. A typed result must be present on the
  executed path. A statement call discards any result.
- if, elif and else accept the same blocks as loops. Conditions require
  bool. Equality (== and !=) compares values of the same type. Ordering
  (<, <=, >, >=) compares integers. Addition and subtraction bind more
  tightly than comparison. Parentheses group expressions.

See [recursive Fibonacci and nested calls](../../tests/integration/functions.bb).

## Planned semantics

A panic terminates execution. A throw can be caught. Neither construct
is currently parsed. Guards, classes, inheritance, formatted strings and
the full numeric model remain future work.
