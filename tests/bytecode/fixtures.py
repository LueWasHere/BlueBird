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
    yield "receiver-uninitialized", image(b"\x67\x00" + words(0, 0) + RET)
    yield "receiver-overwrite", image(MOVE + b"\x67\x00" + words(0, 0) + RET)
    yield "receiver-typed", image(b"\x67\x04" + words(0, 0) + RET, tables={
        3: words(1, 0, 0, 0), 4: words(1, 0, ABSENT, 0, 1, NONE, 0, 0, 12, 5, 0)})
    yield "put-ref-mode", image(b"\x78\x3e" + words(0, 1, 2) + RET)
    yield "append-ref-uninitialized", image(b"\x79\x0c" + words(0, 1) + RET)
    link = b"\x13\x00" + words(0, 0)
    glob = {3: words(1, 0, 0, 0)}
    yield "link-uninitialized", image(link + RET, tables=glob)
    yield "link-type", image(MOVE + link + RET, tables={3: words(1, 0, 5, 0)})
    yield "link-immutable", image(MOVE + link + RET, tables={3: words(1, 0, 0, 1)})
    yield "link-nonlocal", image(MOVE + b"\x13\x01" + words(0, 0) + RET, tables=glob)
    yield "link-outside-entry", image(second=MOVE + link + RET, tables=glob)
    borrow = b"\x66\x04" + words(0, 0, 0)
    yield "borrow-existing", image(MOVE + borrow + RET, tables=glob)
    yield "borrow-uninitialized", image(b"\x66\x00" + words(0, 0, 0) + RET)
    yield "borrow-typed", image(borrow + RET, tables={
        **glob, 4: words(1, 0, ABSENT, 0, 1, NONE, 0, 0, len(borrow + RET), 5, 0)})
    yield "rebind-fresh", image(MOVE + b"\x82\x00" + words(1, 0) + RET,
                                tables={4: words(1, 0, ABSENT, 0, 2, NONE, 0, 0, 22, 0, 0, 0, 0)})
    yield "snapshot-type", image(b"\x77\x0c" + words(0, 42) + RET)
    yield "dynamic-add-mode", image(b"\x27\xfc" + words(0, 1, 2) + RET)
    for code in (0xc1, 0xc2, 0xc3):
        extra = words(0) if code != 0xc1 else b""
        yield f"io-path-type-{code}", image(bytes([code, 12]) + words(0, 1) + extra + RET)
        yield f"io-destination-{code}", image(bytes([code, 8]) + words(ABSENT, 0) + extra + RET)
        if extra:
            yield f"io-data-type-{code}", image(bytes([code, 56]) + words(0, 0, 1) + RET)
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


def execution():
    """Image, expected stdout and optional runtime diagnostic."""
    def frame(code, slots=1, tables=None):
        metadata = words(1, 0, ABSENT, 0, slots, NONE, 0, 0, len(code))
        return image(code, tables={**(tables or {}), 4: metadata + words(0, 0) * slots})

    def binary(op, x, y):
        return bytes([op, 0x3c]) + words(0, x, y)

    for op, result in enumerate([13, 7, 30, 3, 1], 0x20):
        yield f"math-{op}", frame(binary(op, 10, 3) + PRINT + RET), f"{result}\n".encode(), None
    for op, result in enumerate([False, True, False, False, True, True], 0x30):
        yield f"compare-{op}", frame(binary(op, 10, 3) + PRINT + RET), (
            b"true\n" if result else b"false\n"), None
    yield "negative", frame(binary(0x23, ABSENT - 6, 2) + PRINT + RET), b"-3\n", None
    yield "division", frame(binary(0x23, 1, 0) + RET), b"", b"division by zero"
    yield "alias", frame(MOVE + b"\x20\x30" + words(0, 0, 1) + PRINT + RET), b"43\n", None
    yield "branch", frame(binary(0x30, 0, 1) + b"\x42\x00" + words(0, 34) +
                          PRINT + CODE), b"42\n", None
    glob = {3: words(1, 0, 5, 0)}
    read = b"\x11\x04" + words(0, 0)
    yield "global", frame(b"\x12\x03" + words(0, 7) + read + PRINT + RET, tables=glob), b"7\n", None
    yield "unbound", frame(read + RET, tables=glob), b"", b"uninitialized global"
    # Recursive sum(n) uses a separate parameter slot in each activation.
    def call(dest, base):
        return b"\x50\x00" + words(dest, 1, base) + b"\x01\x00"

    main = MOVE + call(0, 0) + PRINT + RET
    body = (b"\x30\x30" + words(1, 0, 0) + b"\x41\x00" + words(1, 68) +
            b"\x21\x30" + words(1, 0, 1) + call(1, 1) +
            b"\x20\x00" + words(0, 0, 1) + b"\x02\x00" + words(0))

    def nested(body, handlers=(), result=5):
        funcs = (words(2, 0, ABSENT, 0, 1, NONE, 0, 0, len(main), 0, 0) +
                 words(1, ABSENT, 1 << 16, 2, result, 0, len(main), len(body), 5, 0, 0, 0))
        return image(main, handlers, second=body, tables={4: funcs})

    yield "sum", nested(body), b"903\n", None
    yield "depth", nested(call(0, 0) + body[-6:]), b"", b"call stack overflow"
    yield "missing-result", nested(RET, result=0), b"", b"missing return value"
    handler = [words(0, 10, 26, 26, 18, 0)]
    yield "unwind", nested(b"\x91\x02" + words(1), handler), b"silent\n", None
    yield "panic", nested(b"\x92\x02" + words(1), handler), b"", b"panic"
    for tag, raw, out in [(5, pack("<q", -9), b"-9"), (9, pack("<Q", 2**64-1), b"18446744073709551615"),
                          (10, pack("<f", 2.5), b"2.5"), (15, words(3) + b"a\0b", b"a\0b")]:
        constants = words(2) + image()[204:216] + bytes([tag]) + raw
        load = b"\x11\x08" + words(0, 1)
        yield f"constant-{tag}", frame(load + PRINT + RET, tables={1: constants}), out+b"\n", None
        if tag == 9:
            yield "overflow", frame(load + b"\x20\x30" + words(0, 0, 1) + RET,
                                    tables={1: constants}), b"", b"overflow"
    yield "cast", frame(MOVE + b"\xa0\x00" + words(0, 15, 0) + PRINT + RET), b"42\n", None
    yield "narrow-cast", frame(binary(0x20, 127, 1) + b"\xa0\x00" + words(0, 2, 0) + RET), b"", b"out of range"
    yield "negate", frame(MOVE + b"\x25\x00" + words(0, 0) + PRINT + RET), b"-42\n", None
    yield "positive", frame(MOVE + b"\x26\x00" + words(0, 0) + PRINT + RET), b"42\n", None
    yield "not", frame(binary(0x30, 1, 2) + b"\x36\x00" + words(0, 0) + PRINT + RET), b"true\n", None
    yield "reset", frame(MOVE + b"\x10\x00" + words(0) + CODE), b"42\n", None
    yield "range", image(binary(0x22, 64, 2) + RET, tables={
        4: words(1, 0, ABSENT, 0, 1, NONE, 0, 0, 16, 2, 0)}), b"", b"out of range"
    yield "signed-overflow", frame(b"\x11\x08" + words(0, 1) +
        b"\x23\x30" + words(0, 0, ABSENT) + RET, tables={
        1: words(2) + image()[204:216] + b"\x05" + pack("<q", -(2**63))}), b"", b"overflow"
    yield "multi-print", frame(b"\x00\x00" + MOVE + b"\x11\x0c" + words(1, 7) +
        b"\xc0\x00\0\0" + words(0) + b"\x02\x00" + RET, 2), b"42 7\n", None
    error = b"\x90\x08" + words(0, 18, 0) + b"\x91\x00" + words(0)
    yield "error", frame(error), b"", b"uncaught throw: <entry>"
