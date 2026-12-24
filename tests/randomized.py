"""Seeded grammar fuzzing with an independent arithmetic oracle."""
import argparse
from pathlib import Path
from random import Random
from subprocess import run
from tempfile import TemporaryDirectory

parser = argparse.ArgumentParser()
parser.add_argument("--seed", type=int, required=True)
parser.add_argument("--cases", type=int, default=12)
args = parser.parse_args()
rng = Random(args.seed)
cli = "build/bluebird"


def expression(depth):
    if not depth or rng.randrange(5) == 0:
        n = rng.randrange(1, 8)
        return str(n), n
    left, x = expression(depth - 1)
    right, y = expression(depth - 1)
    op, value = rng.choice([("+", x + y), ("-", x - y), ("*", x * y)])
    gap = rng.choice([" ", "  ", "\t"])
    return f"({left}{gap}{op}{gap}{right})", value


def check(*command, output=b"", reject=False):
    p = run(command, timeout=5, capture_output=True)
    if (p.returncode != int(reject) or p.stdout != output or bool(p.stderr) != reject
            or b"Sanitizer" in p.stderr or b"runtime error:" in p.stderr):
        raise AssertionError(p)


with TemporaryDirectory() as temp:
    src = Path(temp) / "case.bb"
    image = src.with_suffix(".bbc")
    for i in range(args.cases):
        expr, value = expression(3)
        body = f"print({expr})"
        program = rng.choice([body, f"if true {{ {body} }}", f"if true\n    {body}"]) + "\n"
        expected = f"{value}\n".encode()
        flags = rng.choice([[], ["--release"], ["--strip"], ["--release", "--strip"]])
        try:
            src.write_text(program)
            check(cli, "check", src)
            check(cli, src, output=expected)
            check(cli, "build", src, "-o", image, *flags)
            src.unlink()
            check(cli, "verify", image)
            for runner in (cli, "build/bbvm"):
                check(runner, image, output=expected)
            # An incomplete expression and an incomplete BBVM header must fail.
            src.write_text(f"print({expr}\n")
            check(cli, "check", src, reject=True)
            image.write_bytes(image.read_bytes()[:rng.randrange(1, 12)])
            check(cli, "verify", image, reject=True)
            image.unlink()
        except Exception:
            print(f"seed={args.seed} case={i} flags={flags} source={program!r}")
            raise
print(f"Passed {args.cases} cases with seed {args.seed}")
