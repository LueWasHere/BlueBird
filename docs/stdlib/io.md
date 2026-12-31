# std.io · Files

[Standard library](README.md) · [Documentation](../README.md)

For a small file, use [read_text](#read_text), [write_text](#write_text)
or [append_text](#append_text). For binary data, streaming or in-place
edits, use [open](#open). All four functions are available without imports.

Paths are relative to the process working directory. Both launchers use
your OS permissions and follow symbolic links. Run the examples in a scratch
directory because they create or replace files. Use [join_path](path.md#join_path)
to assemble a path.

Use regular files that support seeking and positioned reads. The VM
determines EOF by reading, so a reported size of zero does not by itself
mean an empty file. Pipes and sockets are unsupported. Filesystem failures, empty paths,
embedded NULs in paths and paths longer than 4095 bytes raise `IOError`.
Text uses byte-preserving strings with no encoding or newline conversion.
A Linux file-size limit can raise `IOError` during a write or truncation.
Bytes written before the failure remain in the file. Check the cursor
before deciding whether to resume a write. If descriptors run out,
both handles and shortcuts collect unreachable handles and retry opening
once. Live handles stay open. If the retry fails, the call raises `IOError`.
VM memory exhaustion remains fatal.

## open

`open(path: string, mode: string)`

Returns an opaque file handle. Use an unannotated binding. An invalid mode
or failure to open the file throws `IOError`. The parent directory must exist.

| First letter | Access | Missing file | Existing file | Initial position |
|---|---|---|---|---|
| `r` | Read | Error | Preserve | Start |
| `w` | Write | Create | Empty the file | Start |
| `a` | Write | Create | Preserve | End |
| `x` | Write | Create | Error | Start |

Add `+` for both reading and writing. Add `b` for binary or `t` for text
(the default). Both `rb+` and `r+b` work. With append mode, every write
goes to the end even after seeking. Use `r+` to edit an existing file.

```bluebird
f = open("packet.bin", "w+b")
f.write([0, 255, 10, 128])
f.seek(1)
f.write([42])
f.seek(0)
print(f.read())
f.close()
```

**Output**

```text
[0, 42, 10, 128]
```

Assignment, argument passing and returns share one cursor and closed state.
Close explicitly when finished. Unreachable handles are closed during
garbage collection. A caught exception does not close a reachable handle.
For cleanup on a failed operation, close before rethrowing.

```bluebird
f = open("log.txt", "w")
try
    f.write("started")
    f.flush()
catch err: IOError
    f.close()
    throw err
f.close()
print(read_text("log.txt"))
```

**Output**

```text
started
```

### Handle methods

Wrong access mode, invalid arguments and use after close raise `IOError`.
On open handles the messages `unknown file operation` and
`wrong argument count for file operation` distinguish a misspelled method
from a call with too many or too few arguments.
Byte offsets and sizes are integers. Methods marked `none` produce no value.

| Method | Result and behavior |
|---|---|
| `f.read_bytes([size])` | Binary mode only. Read up to `size` bytes (default all remaining) as immutable [bytes](../builtins/README.md#bytes). EOF returns an empty sequence. |
| `f.read([size])` | Read up to `size` bytes, defaulting to all remaining bytes. Returns a string in text mode or a list of byte integers in binary mode. Zero bytes or EOF gives `""` or `[]`. |
| `f.readline([size])` | Like `read`, stopping after the first LF byte (included), the requested limit or the per-call cap, whichever comes first. A long line can span calls. |
| `f.write(data)` | Write a text string or, in binary mode, packed bytes or a list of integers from 0 through 255. Validates all bytes before writing. Returns the number of bytes written on success. |
| `f.tell()` | Return the current byte offset from the start. |
| `f.seek(offset[, origin])` | Return the new position. Origin 0 means start (default), 1 means current position and 2 means end. A negative resulting position fails. |
| `f.truncate([size])` | Set the length to a nonnegative byte count, defaulting to the current position. Extending fills the gap with zeros. Leaves the cursor unchanged. Returns `none`. |
| `f.flush()` | Request OS synchronization of writable file data via `fsync`. Read-only handles need no work. Returns `none`. |
| `f.close()` | Release the descriptor for all copies. Safe to repeat. Returns `none`. |

```bluebird
f = open("packet.bin", "w+b")
f.write(bytes([0, 255, 65]))
f.seek(0)
print(list(f.read_bytes(2)), f.read_bytes() == bytes("A"))
f.close()
```

**Output**

```text
[0, 255] true
```

A text read can return up to 16 MiB. A binary read or write can transfer
up to 1 MiB, including packed transfers. A `read` exceeding
the result cap throws before moving the cursor. Stream larger files in
small chunks. A failed transfer can advance the cursor. Use `tell` to check.

```bluebird
write_text("events.txt", "one\ntwo")
f = open("events.txt", "r+")
print(len(f.readline()), f.tell())
f.truncate()
f.seek(0)
total = 0
while true
    chunk = f.read(3)
    if len(chunk) == 0 { break }
    total = total + len(chunk)
f.close()
print(total)
```

**Output**

```text
4 4
4
```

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

The VM writes a sibling temporary file, synchronizes and closes it, then
renames it over the target. A failed write preserves the previous contents.
This requires a writable directory. New files use private permissions and
existing regular files retain their ordinary permission bits. Replacement
creates a new inode, so existing open handles and hard links still refer to
the old content. Symbolic link destinations are rejected. Append and explicit
file handles still operate in place. File failures include the path and OS
reason when available.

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
