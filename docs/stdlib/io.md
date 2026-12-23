# std.io · Whole-file I/O

[Standard library](README.md) · [Documentation](../README.md)

Relative paths start in the working directory of the process. Both launchers
use your OS permissions and follow symbolic links. Run these examples in a
scratch directory because they create or replace files. Use
[`join_path`](path.md#join_path) to assemble a path.

All three operations require regular files and throw `IOError` on filesystem
failure or an empty path, embedded NUL or path longer than 4095 bytes.
Writes are synchronous and may leave partial changes on failure. Neither
writer adds a newline. Strings preserve bytes, including NUL in file contents.
There is no encoding conversion. Streaming and seekable handles are planned.

## read_text

`read_text(path: string) -> string | !IOError`

Read all of `path` into a string. An empty file returns `""`. A missing file or a read above 16 MiB throws `IOError`. Catch it at the call site if the file is optional.

```bluebird
write_text("notes.txt", "first draft")
try
    print(read_text("notes.txt"))
catch err: IOError
    print(err.message)
```

**Output**

```text
first draft
```

See also [`write_text`](#write_text), [`append_text`](#append_text).

## write_text

`write_text(path: string, data: string) -> none | !IOError`

Replace the entire contents of `path` with `data`. Creates a missing file when the parent directory exists. Use an empty string to clear the file. Returns no value.

```bluebird
write_text("draft.txt", "long version")
write_text("draft.txt", "short")
print(read_text("draft.txt"))
```

**Output**

```text
short
```

See also [`read_text`](#read_text), [`append_text`](#append_text).

## append_text

`append_text(path: string, data: string) -> none | !IOError`

Add `data` at the end of `path` without replacing previous bytes. Creates a missing file if its parent exists. Returns no value.

```bluebird
write_text("log.txt", "start\n")
append_text("log.txt", "finish")
print(read_text("log.txt"))
```

**Output**

```text
start
finish
```

See also [`write_text`](#write_text), [`read_text`](#read_text).
