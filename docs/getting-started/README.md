# Run your first BlueBird program

[Documentation](../README.md) · [Next lesson](../tutorial/README.md)

On Linux x86-64 or ARM64, install GNU Make and a C17 compiler such as GCC.
Use Git and the GitHub CLI to get the development version. If you already
have this checkout, start with the last two commands in the project root.

```sh
gh repo clone LueWasHere/BlueBird -- --branch dev
cd BlueBird
make
./build/bluebird bluebird/examples/00_minimal.bb
```

Expect `ok`. Keep the compiler in `build/` so it can find the standard library.
Save this next program as `hello.bb` in the repository root.

```bluebird
name = "BlueBird"
print(f"Hello, {name}!")
```

**Output**

```text
Hello, BlueBird!
```

Run it from the same directory. The first command checks the program without
running it. The second compiles and runs it in memory.

```sh
./build/bluebird check hello.bb
./build/bluebird hello.bb
```

To keep a compiled copy, build a bytecode image. The standalone VM runs
that image without the compiler or the original source.

```sh
./build/bluebird build hello.bb
./build/bluebird verify hello.bbc
./build/bbvm hello.bbc
```

Both runs should print the same greeting. Verification checks bytecode
structure. Only run programs you trust, since they can access files under
your account. See [CLI options](../cli/README.md) for debug and native loading controls.
