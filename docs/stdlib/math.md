# std.math · Numbers

[Standard library](README.md) · [Documentation](../README.md)

Pass comparable numeric operands to the first three functions. Use explicit casts for mixed arithmetic. Ordering accepts mixed numeric values. Invalid
numeric operations are fatal. Only the cases marked `ValueError` below
raise catchable errors.

## min

`min(a, b)`

Return the smaller of `a` and `b`. On equality return `b`.

```bluebird
print(min(-4, 2))
```

**Output**

```text
-4
```

See also [`max`](#max), [`clamp`](#clamp).

## max

`max(a, b)`

Return the larger of `a` and `b`. On equality return `b`.

```bluebird
print(max(1.5, 2.5))
```

**Output**

```text
2.5
```

See also [`min`](#min), [`clamp`](#clamp).

## clamp

`clamp(value, low, high)`

Return `value` limited to the inclusive interval from `low` to `high`. Equal limits are valid. Reversed limits throw `ValueError`.

```bluebird
print(clamp(-1, 0, 10), clamp(5, 0, 10), clamp(11, 0, 10))
```

**Output**

```text
0 5 10
```

See also [`min`](#min), [`max`](#max).

## gcd

`gcd(a: int64, b: int64) -> int64`

Return the nonnegative greatest common divisor of signed integers `a` and `b`. Two zeros give zero. Throws `ValueError` if the result is 2⁶³, which exceeds signed 64-bit range.

```bluebird
print(gcd(-54, 24), gcd(0, 0))
```

**Output**

```text
6 0
```

See also [`max`](#max).

## sign

`sign(value) -> int64`

Returns -1, 0 or 1 for a numeric value.

```bluebird
from std.math import sign
print(sign(-3.5), sign(0), sign(42))
```

**Output**

```text
-1 0 1
```

## lcm

`lcm(x: int64, y: int64) -> int64`

Returns the nonnegative least common multiple.
Zero with any other integer gives zero. An unrepresentable result raises
`ValueError`. Multiplication follows division by the common factor.

`min`, `max` and `clamp` compare integers with floats directly and preserve the
selected operand. Two strings use bytewise lexicographic order.

```bluebird
from std.math import lcm
print(lcm(12, 18), lcm(0, 4))
```

**Output**

```text
36 0
```
