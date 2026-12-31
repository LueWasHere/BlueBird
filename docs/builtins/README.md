# Built-ins

[Documentation](../README.md) · [Standard library](../stdlib/README.md)

These operations work without the standard library. Invalid argument types
and writes to immutable bindings remain fatal. Explicit casts can throw
[recoverable errors](../language/error-recovery.md).

## print

`print(value, ...)` writes values separated by spaces followed by a newline
to standard output. This statement has no result. Use [string](#string)
or interpolation to prepare text for [file output](../stdlib/io.md).

```bluebird
print("round", 3, true)
```

**Output**

```text
round 3 true
```

## len

`len(value)` returns an integer counting bytes in a string or `bytes` value, elements in a
list or entries in a dictionary. Empty collections give zero. Use
[`count`](../stdlib/collections.md#count) for occurrences of a particular value.

```bluebird
print(len("é"), len([]), len({"one": 1}))
```

**Output**

```text
2 0 1
```

## append

`append(items, value)` updates a mutable list binding and produces no value.
The element can have any supported value type. `append(@alias, value)`
updates the referenced binding. Without `@` the alias detaches.
See [collection updates](../language/README.md#operators-and-collections).

```bluebird
items = [1]
alias = ref items
append(@alias, 2)
print(items)
```

**Output**

```text
[1, 2]
```

## Numeric conversions

Call a type as `type(value)`. The result must fit that type. A narrow
conversion checks the value at that point. Annotate a binding to enforce
a range on future assignments too.

| Conversion | Input and result |
|---|---|
| `int8`, `int16`, `int32`, `int64` | Signed integer of the specified width. Floats truncate toward zero. Booleans convert to 0 or 1. |
| `Uint8`, `Uint16`, `Uint32`, `Uint64` | Unsigned integer in the range 0 through 2ⁿ − 1 for width n. |
| `float32`, `float64` | Finite floating-point number from integer or floating input. Narrowing may round. |
| `Ufloat32`, `Ufloat64` | Same precision rules, with negative results rejected. |

Numeric conversions also accept [decimal strings](../language/README.md#executable-subset).
Integer targets truncate the exact decimal toward zero before range checking.
For example, `Uint8("-0.5")` gives zero. Floating targets accept digit-only
text outside the integer range when representable.
Malformed numeric text throws `ValueError`. Out-of-range numeric conversions
throw `OverflowError`. A string of the wrong byte length for `char` or an
integer outside 0 through 255 when packing `bytes` throws `ValueError`.

```bluebird
print(int32("-42"), Uint8(255), int64(-2.9))
print(float64(3) / 2.0, Ufloat32("0.5"))
```

**Output**

```text
-42 255 -2
1.5 0.5
```

## bool

`bool(value)` accepts a boolean or number. Zero gives false, other numbers
give true. Conditions already require a boolean. See [numeric conversions](#numeric-conversions)
for the reverse conversion.

```bluebird
print(bool(0), bool(-1), int32(true))
```

**Output**

```text
false true 1
```

## string

`string(value)` returns the display representation as a string. A string
passes through unchanged. For formatted messages see [interpolation](../language/README.md#operators-and-collections).

```bluebird
print("score=" + string(12))
```

**Output**

```text
score=12
```

## char

`char(value)` accepts a string of exactly one byte. A multibyte UTF-8 character
does not fit. See [len](#len).

```bluebird
print(char("A"))
```

**Output**

```text
A
```

## bytes

`bytes(value)` packs a list of integers from 0 through 255 or takes a string's
raw bytes. Passing an existing byte sequence preserves its value. `list(data)`
makes an independent integer list. `string(data)` preserves every byte,
including zero, without checking UTF-8. Printing the sequence directly
shows `<bytes>`. Use a list to inspect individual values.

```bluebird
packet: bytes = bytes([0, 255]) + bytes("AB")
print(len(packet), packet[1], list(packet))
print(bytes(string(packet)) == packet)
```

**Output**

```text
4 255 [0, 255, 65, 66]
true
```

## Collection and callable checks

Use `list`, `dict` and `callable` as annotations. They check the assigned
value. Only `list` also supports conversion from bytes. Use literals to create collections
and [named functions](../language/README.md#named-functions-as-values) for callables.

```bluebird
fn double(n) { return n * 2 }
f: callable = double
xs: list = [3]
d: dict = {"n": 4}
print(f(xs[0]), d["n"])
```

**Output**

```text
6 4
```
