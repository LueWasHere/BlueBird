# std.string · Byte strings

[Standard library](README.md) · [Documentation](../README.md)

Comparisons are case-sensitive. Offsets and lengths count bytes, including
when the source is UTF-8. Invalid ranges, a negative repeat count and empty search separators raise catchable errors. Invalid operand types are fatal.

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

Return `text` without leading or trailing ASCII whitespace (space, tab, LF, VT, FF and CR). Unicode whitespace such as a nonbreaking space is preserved. Interior whitespace is preserved.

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

## byte_slice

`byte_slice(data: bytes, first: int64, last: int64) -> bytes`

Copy a half-open range of bytes. Invalid bounds raise `ValueError`.

```bluebird
from std.string import byte_slice
print(string(byte_slice(bytes("blue"), 1, 3)))
```

**Output**

```text
lu
```

## slice_text

`slice_text(text: string, first: int64, last: int64) -> string`

Slice by byte offset, including the start and excluding the end. Invalid bounds raise `ValueError`. Use UTF-8 character boundaries to keep a valid UTF-8 result.

```bluebird
from std.string import slice_text
print(slice_text("bluebird", 4, 8))
```

**Output**

```text
bird
```

## lower

`lower(text: string) -> string`

Lowercase ASCII letters. Other bytes are preserved.

```bluebird
from std.string import lower
print(lower("BlueBIRD"))
```

**Output**

```text
bluebird
```

## upper

`upper(text: string) -> string`

Uppercase ASCII letters. Other bytes are preserved.

```bluebird
from std.string import upper
print(upper("BlueBird"))
```

**Output**

```text
BLUEBIRD
```

## replace

`replace(text: string, old: string, replacement: string) -> string`

Replace non-overlapping matches left to right. An empty search string raises `ValueError`.

```bluebird
from std.string import replace
print(replace("one and one", "one", "two"))
```

**Output**

```text
two and two
```

## repeat

`repeat(text: string, copies: int64) -> string`

Repeat a string a nonnegative number of times. A negative count raises `ValueError`.

```bluebird
from std.string import repeat
print(repeat("ha", 3))
```

**Output**

```text
hahaha
```

## repr

`repr(value) -> string`

Quote strings recursively for debugging. Escape control characters, quotes,
backslashes and non-ASCII bytes. This display format is unsuitable for
serialization. Ordinary print output stays unchanged.

```bluebird
from std.string import repr
print(repr([""]), repr([]))
```

**Output**

```text
[""] []
```
