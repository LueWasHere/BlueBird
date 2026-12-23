# Build a scoreboard

[Documentation](../README.md) · [Getting started](../getting-started/README.md)

Run each example independently as `build/bluebird scores.bb`. The last
example writes `scores.txt` in the working directory. Use a scratch directory
or change the filename if that file matters.

## Turn a line into numbers

A list can grow as you process input. The loop visits each field in order.
`int32` converts the decimal string before arithmetic. Use known numeric
input here because malformed numeric casts terminate execution.

```bluebird
scores = []
for field in split("8, 12, 10", ",")
    append(scores, int32(trim(field)))
print(scores, sum(scores))
```

**Output**

```text
[8, 12, 10] 30
```

## Give the calculation a contract

A function can reject an empty list before dividing. Convert both operands
to floating point to keep the fractional part. A typed catch handles just
the named error.

```bluebird
fn average(scores: list) -> float64 | !ValueError
    guard len(scores) > 0 else
        throw ValueError("no scores")
    return float64(sum(scores)) / float64(len(scores))

try
    print(average([8, 11]))
    print(average([]))
catch err: ValueError
    print(err.message)
```

**Output**

```text
9.5
no scores
```

## Save a report

The file helpers are available automatically. Write replaces existing
contents. Append adds the next bytes, so supply the line break yourself.

```bluebird
scores = [8, 12, 10]
try
    write_text("scores.txt", f"Rounds: {len(scores)}\n")
    append_text("scores.txt", f"Total: {sum(scores)}")
    print(read_text("scores.txt"))
catch err: IOError
    print(err.message)
```

**Output**

```text
Rounds: 3
Total: 30
```

Try adding another score. Then move `average` into a sibling file as a
`pub fn` and [import it](../language/README.md#local-modules).
See [std.io](../stdlib/io.md) for limits and [std.collections](../stdlib/collections.md)
for other list operations.
