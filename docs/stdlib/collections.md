# std.collections · Lists

[Standard library](README.md) · [Documentation](../README.md)

These functions leave the input list unchanged. They raise no catchable
errors. Unsupported comparisons or additions and arithmetic overflow are
fatal VM errors. See [built-ins](../builtins/README.md) for `len` and `append`.

## contains

`contains(items: list, value) -> bool`

Return whether any element of `items` equals `value` using ordinary `==`. Stops on the first match. An empty list returns false.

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

Return the number of elements in `items` equal to `value` using `==`. Returns zero for an empty list.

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
