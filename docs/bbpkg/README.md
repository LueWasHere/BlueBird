# BlueBird package manager (`bbpkg`)

`bbpkg` installs and verifies reproducible dependencies for BlueBird projects.
It keeps module metadata in the existing [`bluebird.toml`](../extensions/README.md#author-manifest-v1)
format untouched, records project dependencies in `bbpkg.toml`, pins cryptographic
digests in `bbpkg.lock`, and materializes verified modules into a local module root
that `bluebird` and `bbvm` load explicitly via `--module-root`.

The compiler and VM never read `bbpkg.toml`, never download dependencies, and
never search a package directory implicitly.

## Commands

Run `build/bbpkg` from the repository root after building with `make`.

| Command | Effect |
|---|---|
| `bbpkg --help` | Print command usage and exit `0`. |
| `bbpkg --version` | Print the build identifier and supported formats. |
| `bbpkg init [DIR] [--name NAME]` | Create a starter `bbpkg.toml` in `DIR` (default `.`). Rejects an existing manifest. |
| `bbpkg add [DIR] (--path PATH \| --archive FILE \| --url URL) [--ca-bundle FILE] [--pin] [--no-install]` | Resolve a package source, infer its module name, version, and digest, add `[dependencies.<name>]` to `bbpkg.toml`, and install + lock (unless `--no-install`). |
| `bbpkg remove [DIR] NAME [--no-install]` | Remove `[dependencies.NAME]` from `bbpkg.toml`, remove it from `bbpkg.lock`, and delete its installed directory from `module_root` (unless `--no-install`). |
| `bbpkg pack MODULE_DIR [--check] [-o FILE.bbpkg]` | Validate a module directory and write a deterministic ZIP-based `.bbpkg` archive. Default output is `<name>-<version>.bbpkg` in the current directory. |
| `bbpkg inspect FILE.bbpkg` | Validate a `.bbpkg` archive without extracting it and print its module identity, version, archive SHA-256, tree SHA-256, and sorted file entries. |
| `bbpkg install [DIR] [--frozen] [--offline]` | Resolve dependencies from `bbpkg.toml`, verify digests against `bbpkg.lock` (creating or updating `bbpkg.lock` unless `--frozen`), and atomically materialize each package into `module_root`. |
| `bbpkg update [DIR]` | Re-resolve dependencies from `bbpkg.toml`, verify any explicit manifest `sha256`, rewrite `bbpkg.lock`, and reinstall into `module_root`. |
| `bbpkg verify [DIR]` | Verify `bbpkg.toml`, `bbpkg.lock`, and every installed module in `module_root` completely offline. |
| `bbpkg list [DIR]` | Print the project's declared and locked dependencies in sorted name order. |

Exit statuses:

- `0`: success.
- `1`: manifest, archive, lockfile, checksum, filesystem, or network error.
- `2`: invalid CLI usage or arguments.

## Project manifest (`bbpkg.toml`)

`bbpkg.toml` uses the same strict TOML profile as `bluebird.toml`: valid UTF-8,
at most 64 KiB, no NUL bytes, whole-line `#` comments, double-quoted printable
ASCII strings without escapes, and integer literal `1` for `format`. Unknown or
repeated tables and keys are rejected.

```toml
format = 1

[project]
name = "demo_app"
version = "0.1.0"
module_root = ".bbpkg/modules"

[dependencies.mathx]
version = "1.0.0"
path = "../vendor/mathx"

[dependencies.geom]
version = "1.2.0"
archive = "vendor/geom-1.2.0.bbpkg"
sha256 = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"

[dependencies.remote_lib]
version = "0.2.0"
url = "https://127.0.0.1:8443/remote_lib-0.2.0.bbpkg"
sha256 = "fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210"
ca_bundle = "certs/ca.pem"
```

### Rules

- `format = 1` is required before the first table.
- `[project]` is required:
  - `name`: ASCII identifier (`[A-Za-z_][A-Za-z0-9_]*`), excluding `init` and `std`.
  - `version`: three-component `MAJOR.MINOR.PATCH` version (each `0`–`65535`, no leading zeros).
  - `module_root` (optional, default `".bbpkg/modules"`): relative slash-separated path inside the project directory. Rejects absolute paths, `.` and `..` segments, and symlinks resolving outside the project directory.
- `[dependencies.<name>]` declares zero to 128 dependencies:
  - `<name>` must be a valid module identifier matching `[module].name` inside the resolved package's `bluebird.toml`.
  - `version` is required and must match `[module].version` exactly.
  - Exactly one source key is required:
    - `path`: path relative to the project directory pointing to a module directory containing `bluebird.toml` (may traverse parent directories such as `../vendor/mathx`).
    - `archive`: path relative to the project directory pointing to a `.bbpkg` archive.
    - `url`: an `http://` or `https://` URL pointing to a `.bbpkg` archive.
  - `sha256` (optional): 64 lowercase hexadecimal characters. For `archive` and `url` sources it pins the archive's raw SHA-256 digest (`sha256sum`). For `path` sources it pins the package's canonical `tree_sha256`.
  - `ca_bundle` (optional, valid only with `https://` URLs): path relative to the project directory pointing to a PEM certificate authority file.

### Adding and removing dependencies from the CLI

`bbpkg add` infers `<name>` and `version` directly from the target module's
`bluebird.toml` (or `.bbpkg` archive) so you do not need to edit `bbpkg.toml`
by hand:

- `--path PATH` adds a local directory dependency. Pass `--pin` to also record
  its `tree_sha256` as `sha256` in `bbpkg.toml`.
- `--archive FILE` inspects a local `.bbpkg` archive and automatically pins its
  archive `sha256` in `bbpkg.toml`.
- `--url URL [--ca-bundle FILE]` fetches and validates the `.bbpkg` once,
  automatically pins its archive `sha256` in `bbpkg.toml`, and materializes it
  without a second network request.
- Absolute or trailing-slash paths passed to `--path`, `--archive`, or
  `--ca-bundle` are resolved and written as portable relative paths in
  `bbpkg.toml`.
- `--no-install` updates `bbpkg.toml` after validating the source without
  modifying `module_root` or `bbpkg.lock`.
- Adding a dependency name that already exists in `bbpkg.toml` fails without
  modifying the manifest.

`bbpkg remove [DIR] NAME` deletes `[dependencies.NAME]` from `bbpkg.toml` and,
unless `--no-install` is passed, removes `NAME` from `bbpkg.lock` and
`module_root` offline without re-fetching remaining dependencies.

## Package bundles (`.bbpkg`)

A `.bbpkg` file is a standard, inspectable PKZIP archive storing every file
declared by a module's `bluebird.toml` (`bluebird.toml`, `interface`, optional
`source`, and any declared `native.targets` libraries).

### Deterministic packing

Use `bbpkg pack MODULE_DIR --check` to run the sibling BlueBird compiler's
package checks before writing an archive. The directory name must match
the declared module name. A conflicting interface or missing implementation
fails this check. Ordinary pack and offline verify retain their integrity checks.

`bbpkg pack` produces reproducible byte-for-byte identical archives:

- Entry paths are `<name>/<relative-path>` with forward slashes, sorted lexicographically by byte order.
- Compression method is `0` (`STORE`) with IEEE CRC-32 checksums.
- DOS timestamps are fixed to `1980-01-01 00:00:00` (`0x0021` / `0x0000`).
- Unix permissions are normalized to `0644` for regular files and `0755` for `.so` libraries.
- Only files referenced by `bluebird.toml` are packed; untracked files, directories, and symlinks outside the module directory are excluded or rejected.
- Every present native `.so` library is verified as an ELF64 little-endian shared object matching one of the target architectures declared for that path (`linux-x86_64` or `linux-arm64`). Multiple targets may share a single filename (such as `net.so`), and single-host builds may pack a subset of declared targets as long as at least one declared native library is present.

### Security limits and rejections

`bbpkg inspect` and `bbpkg install` reject:

- Archives larger than 32 MiB, more than 256 entries, single entries over 16 MiB, or total extracted bytes over 32 MiB.
- Truncated headers, trailing bytes after the End of Central Directory record, multi-disk archives, ZIP64 extra structures, encrypted entries, or compression methods other than `0` (`STORE`).
- Mismatched local and central directory headers, CRC-32 mismatches, or duplicate entry names.
- Absolute paths, backslashes, `.` or `..` segments, NUL or control characters, symlink mode bits, paths outside `<name>/`, or files not declared by `<name>/bluebird.toml`.

## Lockfile (`bbpkg.lock`) and digests

`bbpkg` computes two SHA-256 digests:

- **`sha256`** (for `archive` and `url` sources): lowercase hex SHA-256 of the raw `.bbpkg` archive bytes.
- **`tree_sha256`** (for all sources): lowercase hex SHA-256 over the sorted declared files in the module (`bluebird.toml`, `interface`, optional `source`, and declared native libraries), hashing `<relpath>\0<decimal-size>\0<raw-bytes>` for each file in byte-sorted `<relpath>` order.

```toml
format = 1
module_root = ".bbpkg/modules"

[package.geom]
version = "1.2.0"
source_kind = "archive"
source = "vendor/geom-1.2.0.bbpkg"
sha256 = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
tree_sha256 = "1111111111111111111111111111111111111111111111111111111111111111"
```

### Reproducibility modes

- **`bbpkg install`**: If `bbpkg.lock` exists, every already-locked dependency whose `version`, `source_kind`, and `source` match `bbpkg.toml` must match its recorded `sha256` and `tree_sha256`. Dependencies not yet in `bbpkg.lock` (or whose source/version changed in `bbpkg.toml`) are resolved, verified against any manifest `sha256`, and written atomically to `bbpkg.lock`.
- **`bbpkg install --frozen`**: Requires `bbpkg.lock` to exist and match `bbpkg.toml` exactly (same `module_root`, same set of packages, same versions and sources). Verifies every digest without modifying `bbpkg.lock`.
- **`bbpkg install --offline`**: Prohibits network requests. Local `path` and `archive` dependencies install normally; `url` dependencies succeed only when already materialized in `module_root` and verified against `bbpkg.lock`'s `tree_sha256`.
- **`bbpkg verify`**: Checks `bbpkg.toml`, `bbpkg.lock`, and every installed directory under `module_root` offline, verifying manifests, versions, declared files, ELF target headers, and `tree_sha256`, and rejecting unexpected files inside installed packages or stale package directories not listed in `bbpkg.lock`.

## HTTP and HTTPS fetching

For `url` dependencies, `bbpkg` performs an HTTP/1.1 `GET` over TCP (or OpenSSL TLS 1.2+ for `https://`).

- TLS verifies peer certificates and endpoint identity (DNS hostname or IP literal) using `ca_bundle` when provided or the system trust store otherwise.
- Requests enforce a bounded deadline (default 15,000 ms; overridable with `BBPKG_TIMEOUT_MS` from `1` to `300000` for testing) and cap responses at 32 MiB.
- Only `200 OK` responses are accepted; redirects and HTTPS-to-HTTP downgrades are rejected.
- Downloaded bytes are verified against any pinned `sha256` before archive parsing or extraction.

## Running installed modules

Pass the project's `module_root` explicitly to `bluebird` and `bbvm`:

```sh
build/bbpkg install
build/bluebird --module-root .bbpkg/modules main.bb
build/bluebird build --module-root .bbpkg/modules main.bb -o main.bbc
build/bluebird --module-root .bbpkg/modules main.bbc
build/bbvm --module-root .bbpkg/modules main.bbc
```

When compiling source files (`run`, `check`, or `build`) with `--module-root DIR`,
the compiler resolves non-`std` imports beside the importing file first, then
checks `DIR/<name>/bluebird.toml` or `DIR/<name>.bb` (rejecting ambiguity if
both exist). Without `--module-root`, source resolution searches only sibling
files. `--no-native` continues to reject native dependencies before loading or
initialization.
