# std.string · Byte strings

[Standard library](README.md) · [Documentation](../README.md)

Comparisons are case-sensitive. Offsets and lengths count bytes, including
when the source is UTF-8. Only an empty separator passed to `split` raises
a catchable exception. Invalid operand types are fatal.

## starts_with

`starts_with(text: string, prefix: string) -> bool`

Return whether `text` begins with `prefix`. An empty prefix always matches.

```bluebird
print(starts_with("bluebird", "blue"))
```

**Output**

```text
true
```

See also [`ends_with`](#ends_with), [`find`](#find).

## ends_with

`ends_with(text: string, suffix: string) -> bool`

Return whether `text` ends with `suffix`. An empty suffix always matches.

```bluebird
print(ends_with("main.bb", ".bb"))
```

**Output**

```text
true
```

See also [`starts_with`](#starts_with), [`find`](#find).

## find

`find(text: string, part: string) -> int64`

Return the first zero-based byte offset of `part` in `text`, or -1 if absent. An empty part matches at zero.

```bluebird
print(find("café!", "!"), find("bird", "x"))
```

**Output**

```text
5 -1
```

See also [`starts_with`](#starts_with), [`ends_with`](#ends_with).

## trim

`trim(text: string) -> string`

Return `text` without leading or trailing spaces, tabs, carriage returns or line feeds. Interior whitespace is preserved.

```bluebird
print(trim("  blue bird\n"))
```

**Output**

```text
blue bird
```

See also [`split`](#split).

## split

`split(text: string, separator: string) -> list`

Cut `text` at each non-overlapping `separator`. Returns a list of strings, preserving empty fields even at the edges. Empty input gives one empty field. An empty separator throws `ValueError`.

```bluebird
parts = split("a::b", ":")
print(len(parts), len(parts[1]))
```

**Output**

```text
3 0
```

See also [`join`](#join), [`trim`](#trim).

## join

`join(parts: list, separator: string) -> string`

Return the strings in `parts` with `separator` between consecutive entries. An empty list gives an empty string. The separator may be empty.

```bluebird
print(join(["blue", "bird"], "-"))
```

**Output**

```text
blue-bird
```

See also [`split`](#split).
