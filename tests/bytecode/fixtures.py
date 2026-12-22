"""Independent BBVM 0.1 test vectors. No compiler or loader dependencies."""
from struct import pack

ABSENT = 0xffffffff
NONE = ABSENT - 1
MOVE = bytes.fromhex("11 0c 00000000 2a000000")
PRINT = bytes.fromhex("c0 00 0000 00000000 0100")
RET = bytes.fromhex("01 00")
CODE = MOVE + PRINT + RET


def words(*values):
    return pack("<" + "I" * len(values), *values)


def image(code=CODE, handlers=(), extra=(), second=b"", tables=None):
    def function(name, start, size):
        return (pack("<IIHHIIIII", name, ABSENT, 0, 0, 1, NONE, 0, start, size)
                + words(0, 0))

    names = [b"<entry>"] + ([b"silent"] if second else [])
    constants = words(len(names)) + b"".join(
        b"\x0f" + words(len(name)) + name for name in names)
    functions = words(len(names)) + function(0, 0, len(code))
    if second:
        functions += function(1, len(code), len(second))
    bodies = [constants, words(0), words(0), functions, words(0),
              code + second, words(len(handlers)) + b"".join(handlers)]
    for section, payload in (tables or {}).items():
        bodies[section - 1] = payload
    sections = [(i, 1, body) for i, body in enumerate(bodies, 1)] + list(extra)
    offset = 32 + 24 * len(sections)
    directory = b""
    for tag, flags, body in sections:
        directory += pack("<IIQQ", tag, flags, offset, len(body))
        offset += len(body)
    header = pack("<4sHHIIIIQ", b"BBVM", 0, 1, 0, len(sections), 32, 0, offset)
    return header + directory + b"".join(body for _, _, body in sections)


def declarations():
    # Entry name doubles as class and global name in separate namespaces.
    return {2: words(1, 0) + b"\x01" + words(0),
            3: words(1, 0, 256, 0),
            5: words(1, 0, 0, 1, 0, 5, 0, 0)}


def valid():
    yield "class", image(tables=declarations())
    wide = (b"\x11\x0c" + words(64, 42) + b"\xc0\0\0\0" + words(64) +
            b"\x01\0" + RET)
    yield "wide", image(wide, tables={
        4: words(1, 0, ABSENT, 0, 65, NONE, 0, 0, len(wide)) + words(0, 0) * 65})
    yield "loop", image(MOVE + PRINT + b"\x30\x3c" + words(0, 1, 2) +
                        b"\x41\x00" + words(0, 10) + RET)
    yield "print", image()
    yield "optional", image(extra=[(999, 0, b"unknown")])
    debug = words(1, 0, ABSENT, 1, 0, 0, 0, 1, 1, 0)
    yield "debug", image(extra=[(8, 0, debug)])
    yield "branch", image(MOVE + b"\x40\x00" + words(16) + PRINT + RET)
    yield "discard", image(b"\x50\x00" + words(ABSENT, 1, 0) + b"\0\0" + CODE,
                           second=RET)
    # Throw a string, catch Error in slot zero, then overwrite it.
    yield "catch", image(b"\x91\x02" + words(0) + CODE, [words(0, 0, 6, 6, 18, 0)])


def invalid():
    golden = image()
    for length in range(len(golden)):
        yield f"cut-{length}", golden[:length]
    edits = {
        "magic": (0, b"X"), "major": (4, b"\x01"), "minor": (6, b"\x02"),
        "feature": (8, words(1)), "count": (12, words(ABSENT)),
        "directory": (16, words(31)), "entry": (20, words(1)),
        "size": (24, words(297)), "flags": (36, words(2)),
        "overlap": (64, words(215)), "duplicate": (56, words(1)),
        "overflow": (48, b"\xff" * 8), "constant-count": (200, words(ABSENT)),
        "tag": (204, b"\xff"), "utf8": (209, b"\xff"),
        "owner": (232, words(0)), "arity": (238, b"\x02"),
        "result": (244, words(5)), "code-length": (256, words(23)),
        "none-slot": (260, words(NONE)), "slot-flags": (264, words(4)),
        "opcode": (272, b"\xb0"), "global-dest": (273, b"\x0d"),
        "unused-mode": (273, b"\x8c"), "slot": (274, words(1)),
        "constant": (273, b"\x08"), "service": (284, b"\x01"),
        "window": (286, words(ABSENT)), "count-window": (290, b"\x02"),
        "late-opcode": (292, b"\xff"),
    }
    for name, (at, value) in edits.items():
        yield name, golden[:at] + value + golden[at + len(value):]
    yield "trailing", golden + b"X"
    yield "required", image(extra=[(999, 1, b"unknown")])
    yield "debug-pc", image(extra=[(8, 0, words(1, 0, ABSENT, 1, 0, 1, 0, 1, 1, 0))])
    yield "partial", image(CODE[:-1])
    yield "fallthrough", image(CODE[:-2])
    yield "uninitialized", image(PRINT + RET)
    yield "reset", image(MOVE + b"\x10\x00" + words(0) + PRINT + RET)
    for target in (1, 6, ABSENT):
        yield f"jump-{target}", image(b"\x40\x00" + words(target))
    # EQ @0,#1,#1 / JT @0,30 / RESET @0 / PRINT / RET
    yield "join", image(b"\x30\x3c" + words(0, 1, 1) +
                        b"\x41\x00" + words(0, 30) + b"\x10\x00" + words(0) + PRINT + RET)
    yield "none-result", image(b"\x50\x00" + words(0, 1, 0) + b"\0\0" + PRINT + RET,
                               second=RET)
    yield "unused-function", image(second=b"\xff\0")
    for label, fields in [
        ("empty", (0, 0, 0, 10, 18, 0)), ("inside", (0, 0, 10, 0, 18, 0)),
        ("pc", (0, 0, 10, 11, 18, 0)), ("type", (0, 0, 10, 10, 5, 0)),
        ("slot", (0, 0, 10, 10, 18, 1)),
    ]:
        yield "handler-" + label, image(handlers=[words(*fields)])

    for label, section, data in [
        ("class-descriptor", 2, words(0)),
        ("duplicate-global", 3, words(2, 0, 256, 0, 0, 256, 1)),
        ("unknown-global-type", 3, words(1, 0, 257, 0)),
        ("self-base", 5, words(1, 0, 1, 0, 0, 0)),
        ("wrong-owner", 5, words(1, 0, 0, 0, 1, 0)),
        ("field-flags", 5, words(1, 0, 0, 1, 0, 5, 4, 0)),
    ]:
        yield label, image(tables={**declarations(), section: data})
    # Back edge removes the first iteration's initialized slot.
    yield "loop-reset", image(MOVE + PRINT + b"\x10\x00" + words(0) +
                              b"\x40\x00" + words(10))
    # The call's normal result never reaches the catch block.
    call = b"\x50\x00" + words(0, 1, 0) + b"\0\0"
    code = call + RET + PRINT + RET
    functions = (words(2, 0, ABSENT, 0, 2, NONE, 0, 0, len(code), 0, 0, 0, 0) +
                 words(1, ABSENT, 0, 0, 0, 0, len(code), 6))
    yield "exception-result", image(code, [words(0, 0, 16, 18, 18, 1)],
                                    second=b"\x91\x02" + words(0), tables={4: functions})
    for name, data in [("nan", b"\x0a" + words(0x7fc00000)),
                       ("negative-ufloat", b"\x0c" + words(0xbf800000)),
                       ("surrogate", b"\x0f" + words(3) + bytes.fromhex("eda080")),
                       ("bool", b"\x01\x02")]:
        yield name, image(tables={1: words(2) + golden[204:216] + data})
    yield "ref-overwrite", image(MOVE + b"\x80\x00" + words(0, 0) + RET)
    yield "immutable-rewrite", image(MOVE + MOVE + RET, tables={
        4: words(1, 0, ABSENT, 0, 1, NONE, 0, 0, 22, 0, 1)})
