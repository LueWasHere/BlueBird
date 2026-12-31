# BlueBird standard library

[Function reference](../../docs/stdlib/README.md) · [File I/O examples](../../docs/stdlib/io.md)

Use explicit imports for `repr`, `sum_from` and dictionary helpers such as `from std.collections import keys`.
Call the functions below directly in a program or local module. The compiler
loads a library module when it sees a call that needs it. Built-ins such as
`print` and `len` work even without the library directory.

```bluebird
words = split(trim("  blue bird  "), " ")
print(join(reverse(words), "-"))  # bird-blue
```

**Output**

```text
bird-blue
```

Local functions, classes and explicit imports take precedence over default
names. You can still write `from std.math import gcd` to document a dependency.
Only public functions are available. The library's own source files use
explicit imports between modules.

The Linux compiler finds `bluebird/std` relative to the compiler executable
in `build/`. Set `BLUEBIRD_STDLIB` to an alternative trusted directory if
you move the compiler. Local imports stay relative to the importing file.
A local `math.bb` cannot override `std.math`. Compiled images include the
functions they need, so standalone BBVM needs no library directory.

| Module | Functions | Behavior |
|---|---|---|
| [std.math](math.bb) | `min`, `max`, `clamp`, `gcd` | Compare compatible numbers. Reversed clamp bounds throw `ValueError`. Signed 64-bit GCD returns zero for two zeros and throws on an unrepresentable result. |
| [std.string](string.bb) | `starts_with`, `ends_with`, `find`, `trim`, `split`, `join` | Byte offsets. Find returns -1 on a miss. Trim removes spaces, tabs, LF and CR. Split preserves empty fields and throws `ValueError` for an empty separator. |
| [std.collections](collections.bb) | `contains`, `count`, `reverse`, `sum` | List helpers use ordinary equality and addition. Reverse returns a new list. Empty sums yield zero. |
| [std.path](path.bb) | `basename`, `dirname`, `join_path` | Linux slash-separated paths. An absolute child replaces the base. No filesystem access or normalization of dot segments. |
| [std.io](io.bb) | [`open`](../../docs/stdlib/io.md#open), `read_text`, `write_text`, `append_text` | Open a shared file handle for text or binary I/O, or use whole-file shortcuts. Read returns a byte-preserving string. Write replaces contents. Append adds bytes. Both create missing files and return no value. |

## File access

**Run only trusted programs.** Both launchers automatically use the current
user's OS permissions. Relative paths use the process working directory.
`write_text` stages a sibling regular file and replaces the target after a
successful write. Append and explicit handle writes can leave partial data. No encoding conversion or newline is added.

```bluebird
try
    print(read_text("notes.txt"))
catch err: IOError
    print(err.type)
```

**Output**

```text
IOError
```

The modules throw `IOError` on filesystem failure, empty or NUL-containing
paths, paths over 4095 bytes and whole-file reads over 16 MiB. Use [bounded reads](../../docs/stdlib/io.md#handle-methods) for larger files. VM resource exhaustion
is still fatal. Checking, building, inspecting and verifying do not execute
the program's file operations.

Run `make test` to include the [library tests](../../tests/selftest/test_stdlib.bb).
