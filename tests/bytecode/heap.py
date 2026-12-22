"""Hand-assembled, source-free BBVM heap and dispatch tests."""
from struct import pack
from fixtures import ABSENT, NONE, RET, image, words


def op(code, *fields, mode=0, count=None):
    data = bytes([code, mode]) + words(*fields)
    return data if count is None else data + pack("<H", count)


def show(base, count=1):
    return pack("<BBHIH", 0xc0, 0, 0, base, count)


def number(slot, value):
    return op(0x11, slot, value, mode=12)


def program(main, methods=(), classes=None, types=None, bindings=None, globals_=None):
    names = [b"entry", b"Counter", b"count", b"init", b"next", b"base", b"Child", b"defaults"]
    pool = words(len(names)) + b"".join(b"\x0f" + words(len(s)) + s for s in names)
    tables = {1: pool}
    if classes:
        tables.update({2: types, 5: classes})
    if globals_:
        tables[3] = globals_
    bindings = bindings or [(0, 0)] * 6
    funcs = words(1 + len(methods), 0, ABSENT, 0, len(bindings), NONE, 0, 0, len(main))
    funcs += b"".join(words(*slot) for slot in bindings)
    code = main
    for name, owner, flags, arity, result, slots, body in methods:
        funcs += words(name, owner, flags + (arity << 16), len(slots), result, 0, len(code), len(body))
        funcs += b"".join(words(t, 0) for t in slots)
        code += body
    tables[4] = funcs
    return image(code, tables=tables)


def cases():
    alias = number(0, 10) + op(0x80, 1, 0)
    write = op(0x81, 1, 20, mode=12)
    link = op(0x13, 0, 1)
    glob = words(1, 0, 0, 0)
    linked = alias + link + write + op(0x11, 2, 0, mode=4)
    yield "link-alias", program(linked + show(0, 3) + RET, globals_=glob), b"20 20 20\n", None
    yield "link-twice", program(alias + link + link + RET, globals_=glob), b"", b"global already initialized"
    rebound = alias + number(2, 7) + op(0x82, 1, 2) + write
    yield "rebind", program(rebound + show(0, 3) + RET), b"10 20 20\n", None
    yield "cycle", program(alias + op(0x82, 0, 1) + RET), b"", b"reference cycle"
    yield "alias", program(alias + write + show(0, 2) + RET), b"20 20\n", None
    yield "detach", program(alias + op(0x10, 0) + number(0, 7) + write + show(0, 2) + RET), b"7 20\n", None
    yield "replace", program(alias + number(1, 7) + show(0, 2) + RET), b"10 7\n", None
    yield "immutable", program(alias + write + RET, bindings=[(5, 1), (0, 0)]), b"", b"immutable"
    make = (1, ABSENT, 0, 1, 0, [2], op(3, 0))
    call = number(0, 10) + op(0x50, 1, 1, 0, count=1)
    churn = (number(2, 10000) + op(0x70, 3, 0, count=2) +
             op(0x21, 2, 2, 1, mode=48) + op(0x34, 4, 2, 0, mode=48) +
             op(0x41, 4, len(call)+10))
    yield "escape", program(call + churn + write + show(1) + RET, [make]), b"20\n", None
    yield "escape-type", program(call + op(0x81, 1, 300, mode=12) + RET, [make]), b"", b"out of range"

    items = number(0, 1) + number(1, 2) + op(0x70, 2, 0, count=2)
    copied = items + op(0x11, 3, 2) + op(0x74, 2, 3, mode=12)
    yield "list", program(copied + op(0x73, 3, 1, 7, mode=60) + show(2, 2) + RET), b"[1, 2, 3] [1, 7]\n", None
    yield "index", program(items + op(0x72, 0, 2, 1, mode=48) + show(0) + RET), b"2\n", None
    yield "bounds", program(items + op(0x72, 0, 2, 2, mode=48) + RET), b"", b"index out of range"
    update = op(0x80, 3, 2) + op(0x74, 3, 9, mode=12)
    yield "alias-list", program(items + update + show(2) + RET), b"[1, 2, 9]\n", None
    # Existing images still use PUT/APPEND on aliases. New explicit writes
    # require an alias even for a value of the right collection type.
    ref = op(0x80, 3, 2)
    for code, args, mode, output in [(0x78, (0, 9), 60, b"[9, 2]\n"),
                                      (0x79, (9,), 12, b"[1, 2, 9]\n")]:
        yield f"strict-{code}", program(items + ref + op(code, 3, *args, mode=mode)
                                        + show(2) + RET), output, None
        yield f"non-alias-{code}", program(items + op(code, 2, *args, mode=mode)
                                           + RET), b"", b"expected reference"
    yield "legacy-put", program(items + ref + op(0x73, 3, 0, 9, mode=60)
                                + show(2) + RET), b"[9, 2]\n", None
    pairs = op(0x11, 0, 2, mode=8) + number(1, 9)
    mapping = pairs + op(0x71, 2, 0, count=2) + op(0x73, 2, 5, 8, mode=56)
    keys = op(0x76, 3, 2) + op(0x75, 4, 2)
    yield "keys", program(mapping + keys + show(2, 3) + RET), b"{count: 9, base: 8} [count, base] 2\n", None
    yield "duplicate-key", program(pairs + op(0x11, 2, 0) + number(3, 2) +
                                   op(0x71, 4, 0, count=4) + RET), b"", b"duplicate key"
    strings = number(0, 42) + op(0xa1, 1, 0) + op(0xa2, 2, 2, 1, mode=8)
    global_text = op(0x12, 0, 2) + op(0x10, 2) + op(0x11, 0, 0, mode=4)
    yield "global-string", program(strings + global_text + show(0) + RET,
                                   globals_=words(1, 0, 15, 0)), b"count42\n", None
    nested = strings + op(0x70, 3, 2, count=1) + op(0x10, 2) + op(0xa1, 0, 3)
    yield "nested", program(nested + show(0) + RET), b"[count42]\n", None
    yield from instances()


def instances():
    counter = words(1) + b"\x01" + words(0)
    types = words(1) + counter
    classes = words(1, 1, 0, 1, 2, 5, 0, 3, 1, 2, 3)
    defaults = (7, 0, 9, 0, NONE, [256], op(0x63, 0, 2, 40, mode=12) + RET)
    init = (3, 0, 5, 0, NONE, [256, 0], op(0x62, 1, 0, 2) +
            op(0x20, 1, 1, 1, mode=48) + op(0x63, 0, 2, 1) + RET)
    bump = (4, 0, 1, 0, 5, [256, 0], init[-1][:-2] + op(2, 1))
    methods = [defaults, init, bump]
    create = op(0x60, 0, 0) + op(0x61, 1, 0, 0, count=0)
    invoke = op(0x51, 3, 1, 4, 0, count=0)
    test = op(0x11, 2, 1) + invoke + op(0x62, 4, 2, 2) + show(3, 2) + RET
    # A wrapper with a Counter field. Borrowing preserves identity across a call.
    wrapper_types = words(2) + counter + words(6) + b"\x01" + words(1)
    wrapper_classes = words(2) + classes[4:] + words(6, 0, 1, 5, 256, 0, 0)
    wrap = create + op(0x60, 2, 1) + op(0x61, 3, 2, 0, count=0) + op(0x63, 3, 5, 1)
    step = op(0x66, 4, 3, 5) + op(0x51, ABSENT, 4, 4, 0, count=0)
    read = op(0x62, 4, 3, 5) + op(0x62, 5, 4, 2) + show(5)
    yield "borrow-field", program(wrap + step + read + RET, methods, wrapper_classes,
                                   wrapper_types), b"42\n", None
    hold = op(0x67, 2, 1) + number(1, 0) + op(0x51, 3, 2, 4, 0, count=0)
    yield "receiver-replaced", program(create + hold + show(3) + RET,
                                       methods, classes, types), b"42\n", None
    yield "instance-copy", program(create + test, methods, classes, types), b"42 41\n", None
    yield "immutable-self", program(create + invoke + RET, methods, classes, types,
                                    [(0, 0), (0, 1), (0, 0), (0, 0)]), b"", b"immutable instance"
    private = words(1, 1, 0, 1, 2, 5, 2, 3, 1, 2, 3)
    yield "private", program(create + test, methods, private, types), b"", b"private field"
    types = words(2) + counter + words(6) + b"\x01" + words(1)
    classes = words(2) + classes[4:] + words(6, 1, 0, 0, 2, 4, 5)
    child_init = (3, 1, 5, 0, NONE, [257], op(0x64, 0, 0, count=0) + RET)
    override = (4, 1, 1, 0, 5, [257, 0], op(0x65, 1, 0, 4, 0, count=0) +
                op(0x20, 1, 1, 1, mode=48) + op(2, 1))
    child = op(0x60, 0, 1) + create[10:] + test
    yield "super", program(child, methods+[child_init, override], classes, types), b"43 41\n", None
    bad = child_init[:-1] + (RET,)
    yield "missing-base", program(child, methods+[bad, override], classes, types), b"", b"base not initialized"


def pressure():
    # Keep an escaped cell alive while allocating 160 MiB of transient strings.
    # The VM caps the heap at 128 MiB. Only the latest concatenation stays live.
    setup = (number(0, 42) + op(0x80, 1, 0) + op(0x10, 0) +
             op(0x11, 2, 0, mode=8) + op(0xa2, 2, 2, 2) * 13 + number(3, 2048))
    loop = (op(0xa2, 4, 2, 2) + op(0x21, 3, 3, 1, mode=48) +
            op(0x34, 5, 3, 0, mode=48) + op(0x41, 5, len(setup)))
    return program(setup + loop + show(1) + RET)
