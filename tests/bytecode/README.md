# BBVM 0.1 conformance

Run `make bytecode-fixtures` or `make test` from the repository root.
These check fixture integrity, current C source behavior and acceptance
or rejection of every image by `build/bluebird verify`. To try one failure,
run `build/bluebird verify tests/bytecode/join.bbc` and look for the
uninitialized slot read at PC 30. The explicit global assignment in `global.bb`
is reserved for Phase 3.

The default suite also exercises both runners without a source file.
It runs each image through verification and both runners as independent
processes. A malformed image must produce a diagnostic and a nonzero
exit with no stdout. A timeout, signal or sanitizer failure fails the test.
Additional images cover checked arithmetic, recursive calls, globals,
typed slots, error propagation and unsupported instructions.

[`heap.py`](heap.py) builds source-free tests for reference lifetimes,
immutable bindings, strings, collection copies and instance dispatch.
Setting `BBVM_GC_STRESS=1` forces collection before every instruction.
A separate test uses normal collection thresholds and allocates 160 MiB
of short-lived strings while retaining an escaped cell.

`make bytecode-conformance` adds compiler round trips. This target is
expected to fail until portable emission is implemented. The source cases compare output and status, including panic details,
after two identical builds in each mode and deletion of the source copy.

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
