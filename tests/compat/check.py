"""Run frozen BBVM 0.1 images without rebuilding them from source."""
from pathlib import Path
from subprocess import run

EXPECTED = {
    "account": b"BalanceError: insufficient funds\n15\n",
    "binary_search": b"0 3 -1 -1\n",
    "catch_iteration": b"0\n1\n2\n",
}
for name, output in EXPECTED.items():
    image = Path(__file__).with_name(name + ".bbc")
    for command, expected in [
        (["build/bluebird", "verify"], b""),
        (["build/bluebird"], output),
        (["build/bbvm"], output),
    ]:
        result = run([*command, image], capture_output=True, timeout=5, check=True)
        if result.stdout != expected or result.stderr:
            raise AssertionError(result)
    print(f"{image.name}: verified and passed both runners")
