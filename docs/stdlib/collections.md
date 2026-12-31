# std.collections · Lists and dictionaries

[Standard library](README.md) · [Documentation](../README.md)

These functions leave their inputs unchanged. Arithmetic overflow in
`sum` throws `OverflowError`. Search skips incomparable values. Integers compare across signedness,
but integers and floats do not match. Containers and objects never match.
Ordinary equality remains strict. Unsupported additions remain fatal. See [built-ins](../builtins/README.md) for `len` and `append`.

## contains

`contains(items: list, value) -> bool`

Return whether any element of `items` equals `value` using the search rules above. Stops on the first match. An empty list returns false.

```bluebird
print(contains([3, 5], 5))
```

**Output**

```text
true
```

See also [`count`](#count).

## count

`count(items: list, value) -> int64`

Return the number of elements in `items` equal to `value` using the search rules above. Returns zero for an empty list.

```bluebird
print(count([1, 2, 1], 1))
```

**Output**

```text
2
```

See also [`contains`](#contains).

## reverse

`reverse(items: list) -> list`

Return a new list containing the elements of `items` in reverse order. Empty input gives an empty list.

```bluebird
xs = [1, 2, 3]
print(reverse(xs), xs)
```

**Output**

```text
[3, 2, 1] [1, 2, 3]
```

See also [`sum`](#sum).

## sum

`sum(items: list)`

Fold `items` from left to right using `+`, starting with the first item. Returns that item for a singleton and integer zero for empty input. Use compatible elements.

```bluebird
print(sum([3, 4, 5]), sum([]))
```

**Output**

```text
12 0
```

See also [`reverse`](#reverse).

## keys

`keys(d: dict) -> list`

Return the keys in insertion order. Import this helper explicitly.

```bluebird
from std.collections import keys
d = {"a": 0, "b": false}
print(keys(d))
```

**Output**

```text
[a, b]
```

## values

`values(d: dict) -> list`

Return a snapshot of the values in insertion order. Import this helper explicitly.

```bluebird
from std.collections import values
d = {"a": 0, "b": false}
print(values(d))
```

**Output**

```text
[0, false]
```

## items

`items(d: dict) -> list`

Return a snapshot of two-element lists containing a key and its value. Import this helper explicitly.

```bluebird
from std.collections import items
d = {"a": 0, "b": false}
print(items(d))
```

**Output**

```text
[[a, 0], [b, false]]
```

## has_key

`has_key(d: dict, key: string) -> bool`

Test whether the key exists, including when its value is false or zero. Import this helper explicitly.

```bluebird
from std.collections import has_key
d = {"a": 0, "b": false}
print(has_key(d, "a"))
```

**Output**

```text
true
```

## get

`get(d: dict, key: string, fallback)`

Return the stored value for an existing key, otherwise return the fallback. All arguments are evaluated before the call. Import this helper explicitly.

```bluebird
from std.collections import get
d = {"a": 0, "b": false}
print(get(d, "b", 42), get(d, "c", 42))
```

**Output**

```text
false 42
```

## sum_from

`sum_from(items: list, seed)`

Start addition at the supplied seed and return it unchanged for an empty list.

```bluebird
from std.collections import sum_from
print(sum_from([], 0.0) + 1.5)
```

**Output**

```text
1.5
```
