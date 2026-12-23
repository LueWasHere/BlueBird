# std.path · Linux paths

[Standard library](README.md) · [Documentation](../README.md)

These functions manipulate strings without accessing the filesystem.
They preserve `.` and `..` components and do not resolve symlinks. They
declare no catchable errors. See [file I/O](io.md) for actual file access.

## basename

`basename(path: string) -> string`

Return the last component of `path`, ignoring trailing slashes. An empty path gives an empty string. A path made entirely of slashes gives `/`.

```bluebird
print(basename("/tmp/logs/"), basename("/"))
```

**Output**

```text
logs /
```

See also [`dirname`](#dirname).

## dirname

`dirname(path: string) -> string`

Return the directory portion of `path`, dropping trailing and separating slashes except at the root. A bare name or empty path gives `.`.

```bluebird
print(dirname("/tmp/logs/"), dirname("log"))
```

**Output**

```text
/tmp .
```

See also [`basename`](#basename), [`join_path`](#join_path).

## join_path

`join_path(base: string, child: string) -> string`

Combine `base` and `child`, inserting a slash if needed. An absolute child replaces the base. An empty argument leaves the other unchanged.

```bluebird
print(join_path("logs", "today"), join_path("logs", "/tmp"))
```

**Output**

```text
logs/today /tmp
```

See also [`dirname`](#dirname), [`basename`](#basename).
