# BBVM 0.1 conformance

Run `make bytecode-fixtures` or `make test` from the repository root.
These check fixture integrity, current C source behavior and acceptance
or rejection of every image by `build/bluebird verify`. To try one failure,
run `build/bluebird verify tests/bytecode/join.bbc` and look for the
uninitialized slot read at PC 30. See `global.bb` for explicit global writes and alias visibility.

The default suite also exercises both runners without a source file.
It runs each image through verification and both runners as independent
processes. A malformed image must produce a diagnostic and a nonzero
exit with no stdout. A timeout, signal or sanitizer failure fails the test.
Additional images cover checked arithmetic, recursive calls, globals,
typed slots, checked conversions and error propagation.

[`heap.py`](heap.py) builds source-free tests for reference lifetimes,
immutable bindings, strings, collection copies and instance dispatch.
Setting `BBVM_GC_STRESS=1` forces collection before every instruction.
A separate test uses normal collection thresholds and allocates 160 MiB
of short-lived strings while retaining an escaped cell.

`make bytecode-conformance` adds compiler round trips and runs as part of
`make test`. Focused fixtures check reproducibility, output, status and
panic details in both debug and stripped modes. The corpus includes all `.bb` files under
`tests/` and `bluebird/examples/`, including negative cases. Compilation
errors must agree with direct execution. For every successful build, both
runners execute default and release images, each with and without
`--strip`, after the source copy is deleted.
They must match direct stdout, exit status, runtime error text and frame
names. Additional cases cover delayed rethrows under forced collection,
all 4,096 frames at the recursion limit, source embedding, omitted maps,
path normalization, incompatible flags and compile-only checks. Direct
diagnostics include source excerpts. Debug images use byte columns, while
stripped images omit source locations. The README Fibonacci functions run
at input 93.

## Cross-architecture verification

Build both runners on each platform from the same revision. From the
repository root on the first machine, choose a new directory outside the
source tree and record the corpus.

```sh
make
python3 tests/bytecode/conformance.py --vm --record ../bbvm-reference
```

Copy that directory, including `results.json`, to the second machine.
Use a trusted snapshot because the comparison executes its bytecode.

```sh
make
python3 tests/bytecode/conformance.py --vm --compare ../bbvm-reference
```

The second compiler must reproduce every recorded image byte for byte.
Both runners then execute the transferred bytes. The comparison checks
stdout, stderr and exit status across machines for each execution mode.
The default `make test` runs local comparisons without saving a snapshot.

## Dynamic operations and listings

`dynamic_add.bb` and `dynamic_each.bb` exercise unannotated parameters,
rebinding, error messages and iteration during mutation. Both runners
must match direct execution in debug and stripped mode.

The heap tests cover legacy PUT and APPEND images alongside strict
PUT_REF and APPEND_REF instructions. The source suite pins ordinary
collection detachment, argument ordering, nested writes, iterator lifetimes
and escaped catch references. A separate forced-collection test checks
that a saved error still reports the first throw site on rethrow.

The listing tests check all 56 mnemonics, branch labels, escaped data,
metadata, source mappings and file replacement. Both tools must reject
every malformed vector before printing a listing. Compare the output of
`build/bluebird disasm tests/bytecode/print.bbc` with [print.bba](print.bba).

## Binary review

The [specification](../../docs/bytecode/) defines the 298-byte `print.bbc`.
Review its bytes with `od -Ax -tx1 -v tests/bytecode/print.bbc`.
The five other pinned files must be rejected.

| File | Reason |
|---|---|
| global-dest.bbc | Byte 273 selects a global destination for MOV |
| handler-pc.bbc | Handler jumps into an operand |
| join.bbc | RESET leaves the print argument uninitialized on one incoming edge |
| late-opcode.bbc | Invalid instruction after print tests whole-image verification |
| none-result.bbc | CALL attempts to capture a NONE return |

`fixtures.py` constructs the full corpus independently of the compiler,
including every shorter prefix of the golden file. The pinned files
guard against accidental generator changes. To materialize all cases,
run the following from this directory in a fresh working folder containing
a copy of `fixtures.py` or use an empty output directory here.

```sh
python3 - <<'PY'
from pathlib import Path
from fixtures import valid, invalid
for label, cases in [('valid', valid()), ('invalid', invalid())]:
    folder = Path('vectors') / label
    folder.mkdir(parents=True)
    for name, data in cases:
        (folder / (name + '.bbc')).write_bytes(data)
PY
```
