# Independent BBVM 0.1 serializer. No compiler or verifier calls.
fn le(value, width)
    octets = []
    for i in 0..width
        append(octets, value % 256)
        value = value / 256
    return bytes(octets)

fn words(values)
    data = bytes([])
    for value in values { data = data + le(value, 4) }
    return data

fn slice(data, first, last)
    octets = []
    for i in first..last { append(octets, data[i]) }
    return bytes(octets)

fn repeat(data, count)
    result = bytes([])
    for i in 0..count { result = result + data }
    return result

fn move_op() { return bytes([17, 12]) + words([0, 42]) }
fn print_op() { return bytes([192, 0, 0, 0]) + words([0]) + bytes([1, 0]) }
fn ret_op() { return bytes([1, 0]) }
fn entry_code() { return move_op() + print_op() + ret_op() }

fn frame_info(name, start, size)
    return words([name, 4294967295, 0, 1, 4294967294, 0, start, size, 0, 0])

fn image(code, handlers, extra, second, tables)
    count = 1
    constants = bytes([15]) + words([7]) + bytes("<entry>")
    functions = frame_info(0, 0, len(code))
    if len(second) > 0
        count = 2
        constants = constants + bytes([15]) + words([6]) + bytes("silent")
        functions = functions + frame_info(1, len(code), len(second))
    handler_table = words([len(handlers)])
    for record in handlers { handler_table = handler_table + record }
    bodies = [words([count]) + constants, words([0]), words([0]),
              words([count]) + functions, words([0]), code + second, handler_table]
    for pair in tables { bodies[pair[0] - 1] = pair[1] }
    sections = []
    for i in 0..len(bodies) { append(sections, [i + 1, 1, bodies[i]]) }
    for record in extra { append(sections, record) }
    offset = 32 + 24 * len(sections)
    directory = bytes([])
    payload = bytes([])
    for section in sections
        body = section[2]
        directory = directory + words([section[0], section[1]]) + le(offset, 8) + le(len(body), 8)
        payload = payload + body
        offset = offset + len(body)
    header = bytes("BBVM") + le(0, 2) + le(1, 2) + words([0, len(sections), 32, 0]) + le(offset, 8)
    return header + directory + payload

fn declarations()
    return [[2, words([1, 0]) + bytes([1]) + words([0])],
            [3, words([1, 0, 256, 0])],
            [5, words([1, 0, 0, 1, 0, 5, 0, 0])]]

fn replace_table(tables, tag, body)
    append(tables, [tag, body])
    return tables

fn frame(code, slots, tables)
    metadata = words([1, 0, 4294967295, 0, slots, 4294967294, 0, 0, len(code)])
    return image(code, [], [], bytes([]), replace_table(tables, 4, metadata + repeat(words([0, 0]), slots)))

fn binary(op, x, y)
    return bytes([op, 60]) + words([0, x, y])

fn call_op(dest, base)
    return bytes([80, 0]) + words([dest, 1, base]) + bytes([1, 0])

fn nested(main, body, handlers, result)
    funcs = words([2, 0, 4294967295, 0, 1, 4294967294, 0, 0, len(main), 0, 0]) +
            words([1, 4294967295, 65536, 2, result, 0, len(main), len(body), 5, 0, 0, 0])
    return image(main, handlers, [], body, [[4, funcs]])

pub fn valid_vectors()
    vectors = []
    append(vectors, ["class", image(entry_code(), [], [], bytes([]), declarations())])
    wide = bytes([17, 12]) + words([64, 42]) + bytes([192, 0, 0, 0]) + words([64]) + bytes([1, 0]) + ret_op()
    append(vectors, ["wide", image(wide, [], [], bytes([]), [[4, words([1, 0, 4294967295, 0, 65, 4294967294, 0, 0, len(wide)]) + (repeat(words([0, 0]), 65))]])])
    append(vectors, ["loop", image(move_op() + print_op() + bytes([48, 60]) + words([0, 1, 2]) + bytes([65, 0]) + words([0, 10]) + ret_op(), [], [], bytes([]), [])])
    append(vectors, ["print", image(entry_code(), [], [], bytes([]), [])])
    append(vectors, ["optional", image(entry_code(), [], [[999, 0, bytes([117, 110, 107, 110, 111, 119, 110])]], bytes([]), [])])
    debug = words([1, 0, 4294967295, 1, 0, 0, 0, 1, 1, 0])
    append(vectors, ["debug", image(entry_code(), [], [[8, 0, debug]], bytes([]), [])])
    append(vectors, ["branch", image(move_op() + bytes([64, 0]) + words([16]) + print_op() + ret_op(), [], [], bytes([]), [])])
    append(vectors, ["discard", image(bytes([80, 0]) + words([4294967295, 1, 0]) + bytes([0, 0]) + entry_code(), [], [], ret_op(), [])])
    append(vectors, ["catch", image(bytes([145, 2]) + words([0]) + entry_code(), [words([0, 0, 6, 6, 18, 0])], [], bytes([]), [])])
    return vectors

pub fn invalid_vectors()
    vectors = []
    append(vectors, ["receiver-uninitialized", image(bytes([103, 0]) + words([0, 0]) + ret_op(), [], [], bytes([]), [])])
    append(vectors, ["receiver-overwrite", image(move_op() + bytes([103, 0]) + words([0, 0]) + ret_op(), [], [], bytes([]), [])])
    append(vectors, ["receiver-typed", image(bytes([103, 4]) + words([0, 0]) + ret_op(), [], [], bytes([]), [[3, words([1, 0, 0, 0])], [4, words([1, 0, 4294967295, 0, 1, 4294967294, 0, 0, 12, 5, 0])]])])
    append(vectors, ["put-ref-mode", image(bytes([120, 62]) + words([0, 1, 2]) + ret_op(), [], [], bytes([]), [])])
    append(vectors, ["append-ref-uninitialized", image(bytes([121, 12]) + words([0, 1]) + ret_op(), [], [], bytes([]), [])])
    link = bytes([19, 0]) + words([0, 0])
    glob = [[3, words([1, 0, 0, 0])]]
    append(vectors, ["link-uninitialized", image(link + ret_op(), [], [], bytes([]), glob)])
    append(vectors, ["link-type", image(move_op() + link + ret_op(), [], [], bytes([]), [[3, words([1, 0, 5, 0])]])])
    append(vectors, ["link-immutable", image(move_op() + link + ret_op(), [], [], bytes([]), [[3, words([1, 0, 0, 1])]])])
    append(vectors, ["link-nonlocal", image(move_op() + bytes([19, 1]) + words([0, 0]) + ret_op(), [], [], bytes([]), glob)])
    append(vectors, ["link-outside-entry", image(entry_code(), [], [], move_op() + link + ret_op(), glob)])
    borrow = bytes([102, 4]) + words([0, 0, 0])
    append(vectors, ["borrow-existing", image(move_op() + borrow + ret_op(), [], [], bytes([]), glob)])
    append(vectors, ["borrow-uninitialized", image(bytes([102, 0]) + words([0, 0, 0]) + ret_op(), [], [], bytes([]), [])])
    append(vectors, ["borrow-typed", image(borrow + ret_op(), [], [], bytes([]), replace_table(glob, 4, words([1, 0, 4294967295, 0, 1, 4294967294, 0, 0, len(borrow + ret_op()), 5, 0])))])
    append(vectors, ["rebind-fresh", image(move_op() + bytes([130, 0]) + words([1, 0]) + ret_op(), [], [], bytes([]), [[4, words([1, 0, 4294967295, 0, 2, 4294967294, 0, 0, 22, 0, 0, 0, 0])]])])
    append(vectors, ["snapshot-type", image(bytes([119, 12]) + words([0, 42]) + ret_op(), [], [], bytes([]), [])])
    append(vectors, ["dynamic-add-mode", image(bytes([39, 252]) + words([0, 1, 2]) + ret_op(), [], [], bytes([]), [])])
    for code in [193, 194, 195]
        extra = bytes([])
        if code != 193 { extra = words([0]) }
        append(vectors, ["io-path-type-" + string(code), image(bytes([code, 12]) + words([0, 1]) + extra + ret_op(), [], [], bytes([]), [])])
        append(vectors, ["io-destination-" + string(code), image(bytes([code, 8]) + words([4294967295, 0]) + extra + ret_op(), [], [], bytes([]), [])])
        if len(extra) > 0
            append(vectors, ["io-data-type-" + string(code), image(bytes([code, 56]) + words([0, 0, 1]) + ret_op(), [], [], bytes([]), [])])
    golden = image(entry_code(), [], [], bytes([]), [])
    for length in 0..len(golden)
        append(vectors, ["cut-" + string(length), slice(golden, 0, length)])
    edits = [["magic", [0, bytes([88])]],
             ["major", [4, bytes([1])]],
             ["minor", [6, bytes([2])]],
             ["feature", [8, words([1])]],
             ["count", [12, words([4294967295])]],
             ["directory", [16, words([31])]],
             ["entry", [20, words([1])]],
             ["size", [24, words([297])]],
             ["flags", [36, words([2])]],
             ["overlap", [64, words([215])]],
             ["duplicate", [56, words([1])]],
             ["overflow", [48, repeat(bytes([255]), 8)]],
             ["constant-count", [200, words([4294967295])]],
             ["tag", [204, bytes([255])]],
             ["utf8", [209, bytes([255])]],
             ["owner", [232, words([0])]],
             ["arity", [238, bytes([2])]],
             ["result", [244, words([5])]],
             ["code-length", [256, words([23])]],
             ["none-slot", [260, words([4294967294])]],
             ["slot-flags", [264, words([4])]],
             ["opcode", [272, bytes([176])]],
             ["global-dest", [273, bytes([13])]],
             ["unused-mode", [273, bytes([140])]],
             ["slot", [274, words([1])]],
             ["constant", [273, bytes([8])]],
             ["service", [284, bytes([1])]],
             ["window", [286, words([4294967295])]],
             ["count-window", [290, bytes([2])]],
             ["late-opcode", [292, bytes([255])]]]
    for row in edits
        name = row[0]
        at = row[1][0]
        value = row[1][1]
        append(vectors, [name, slice(golden, 0, at) + value + slice(golden, at + len(value), len(golden))])
    append(vectors, ["trailing", golden + bytes([88])])
    append(vectors, ["required", image(entry_code(), [], [[999, 1, bytes([117, 110, 107, 110, 111, 119, 110])]], bytes([]), [])])
    append(vectors, ["debug-pc", image(entry_code(), [], [[8, 0, words([1, 0, 4294967295, 1, 0, 1, 0, 1, 1, 0])]], bytes([]), [])])
    append(vectors, ["partial", image(slice(entry_code(), 0, len(entry_code()) -1), [], [], bytes([]), [])])
    append(vectors, ["fallthrough", image(slice(entry_code(), 0, len(entry_code()) -2), [], [], bytes([]), [])])
    append(vectors, ["uninitialized", image(print_op() + ret_op(), [], [], bytes([]), [])])
    append(vectors, ["reset", image(move_op() + bytes([16, 0]) + words([0]) + print_op() + ret_op(), [], [], bytes([]), [])])
    for target in [1, 6, 4294967295]
        append(vectors, ["jump-" + string(target), image(bytes([64, 0]) + words([target]), [], [], bytes([]), [])])
    append(vectors, ["join", image(bytes([48, 60]) + words([0, 1, 1]) + bytes([65, 0]) + words([0, 30]) + bytes([16, 0]) + words([0]) + print_op() + ret_op(), [], [], bytes([]), [])])
    append(vectors, ["none-result", image(bytes([80, 0]) + words([0, 1, 0]) + bytes([0, 0]) + print_op() + ret_op(), [], [], ret_op(), [])])
    append(vectors, ["unused-function", image(entry_code(), [], [], bytes([255, 0]), [])])
    for row in [["empty", [0, 0, 0, 10, 18, 0]], ["inside", [0, 0, 10, 0, 18, 0]], ["pc", [0, 0, 10, 11, 18, 0]], ["type", [0, 0, 10, 10, 5, 0]], ["slot", [0, 0, 10, 10, 18, 1]]]
        label = row[0]
        fields = row[1]
        append(vectors, ["handler-" + label, image(entry_code(), [words(fields)], [], bytes([]), [])])
    for row in [["class-descriptor", 2, words([0])], ["duplicate-global", 3, words([2, 0, 256, 0, 0, 256, 1])], ["unknown-global-type", 3, words([1, 0, 257, 0])], ["self-base", 5, words([1, 0, 1, 0, 0, 0])], ["wrong-owner", 5, words([1, 0, 0, 0, 1, 0])], ["field-flags", 5, words([1, 0, 0, 1, 0, 5, 4, 0])]]
        label = row[0]
        section = row[1]
        data = row[2]
        append(vectors, [label, image(entry_code(), [], [], bytes([]), replace_table(declarations(), section, data))])
    append(vectors, ["loop-reset", image(move_op() + print_op() + bytes([16, 0]) + words([0]) + bytes([64, 0]) + words([10]), [], [], bytes([]), [])])
    call = bytes([80, 0]) + words([0, 1, 0]) + bytes([0, 0])
    code = call + ret_op() + print_op() + ret_op()
    functions = words([2, 0, 4294967295, 0, 2, 4294967294, 0, 0, len(code), 0, 0, 0, 0]) + words([1, 4294967295, 0, 0, 0, 0, len(code), 6])
    append(vectors, ["exception-result", image(code, [words([0, 0, 16, 18, 18, 1])], [], bytes([145, 2]) + words([0]), [[4, functions]])])
    for row in [["nan", bytes([10]) + words([2143289344])], ["negative-ufloat", bytes([12]) + words([3212836864])], ["surrogate", bytes([15]) + words([3]) + bytes([237, 160, 128])], ["bool", bytes([1, 2])]]
        name = row[0]
        data = row[1]
        append(vectors, [name, image(entry_code(), [], [], bytes([]), [[1, words([2]) + slice(golden, 204, 216) + data]])])
    append(vectors, ["ref-overwrite", image(move_op() + bytes([128, 0]) + words([0, 0]) + ret_op(), [], [], bytes([]), [])])
    append(vectors, ["immutable-rewrite", image(move_op() + move_op() + ret_op(), [], [], bytes([]), [[4, words([1, 0, 4294967295, 0, 1, 4294967294, 0, 0, 22, 0, 1])]])])
    return vectors

pub fn execution_vectors()
    vectors = []
    values = [13, 7, 30, 3, 1]
    for i in 0..len(values)
        op = i + 32
        result = values[i]
        append(vectors, ["math-" + string(op), frame(binary(op, 10, 3) + print_op() + ret_op(), 1, []), bytes(string(result) + "\n"), ""])
    values = [false, true, false, false, true, true]
    for i in 0..len(values)
        op = i + 48
        result = values[i]
        append(vectors, ["compare-" + string(op), frame(binary(op, 10, 3) + print_op() + ret_op(), 1, []), bytes(string(result) + "\n"), ""])
    append(vectors, ["negative", frame(binary(35, 4294967295 - 6, 2) + print_op() + ret_op(), 1, []), bytes([45, 51, 10]), ""])
    append(vectors, ["division", frame(binary(35, 1, 0) + ret_op(), 1, []), bytes([]), string(bytes([100, 105, 118, 105, 115, 105, 111, 110, 32, 98, 121, 32, 122, 101, 114, 111]))])
    append(vectors, ["alias", frame(move_op() + bytes([32, 48]) + words([0, 0, 1]) + print_op() + ret_op(), 1, []), bytes([52, 51, 10]), ""])
    append(vectors, ["branch", frame(binary(48, 0, 1) + bytes([66, 0]) + words([0, 34]) + print_op() + entry_code(), 1, []), bytes([52, 50, 10]), ""])
    glob = [[3, words([1, 0, 5, 0])]]
    read = bytes([17, 4]) + words([0, 0])
    append(vectors, ["global", frame(bytes([18, 3]) + words([0, 7]) + read + print_op() + ret_op(), 1, glob), bytes([55, 10]), ""])
    append(vectors, ["unbound", frame(read + ret_op(), 1, glob), bytes([]), string(bytes([117, 110, 105, 110, 105, 116, 105, 97, 108, 105, 122, 101, 100, 32, 103, 108, 111, 98, 97, 108]))])
    main_code = move_op() + call_op(0, 0) + print_op() + ret_op()
    body = bytes([48, 48]) + words([1, 0, 0]) + bytes([65, 0]) + words([1, 68]) + bytes([33, 48]) + words([1, 0, 1]) + call_op(1, 1) + bytes([32, 0]) + words([0, 0, 1]) + bytes([2, 0]) + words([0])
    append(vectors, ["sum", nested(main_code, body, [], 5), bytes([57, 48, 51, 10]), ""])
    append(vectors, ["depth", nested(main_code, call_op(0, 0) + slice(body, len(body) -6, len(body)), [], 5), bytes([]), string(bytes([99, 97, 108, 108, 32, 115, 116, 97, 99, 107, 32, 111, 118, 101, 114, 102, 108, 111, 119]))])
    append(vectors, ["missing-result", nested(main_code, ret_op(), [], 0), bytes([]), string(bytes([109, 105, 115, 115, 105, 110, 103, 32, 114, 101, 116, 117, 114, 110, 32, 118, 97, 108, 117, 101]))])
    handler = [words([0, 10, 26, 26, 18, 0])]
    append(vectors, ["unwind", nested(main_code, bytes([145, 2]) + words([1]), handler, 5), bytes([115, 105, 108, 101, 110, 116, 10]), ""])
    append(vectors, ["panic", nested(main_code, bytes([146, 2]) + words([1]), handler, 5), bytes([]), string(bytes([112, 97, 110, 105, 99]))])
    for row in [[5, bytes([247, 255, 255, 255, 255, 255, 255, 255]), bytes([45, 57])], [9, bytes([255, 255, 255, 255, 255, 255, 255, 255]), bytes([49, 56, 52, 52, 54, 55, 52, 52, 48, 55, 51, 55, 48, 57, 53, 53, 49, 54, 49, 53])], [10, bytes([0, 0, 32, 64]), bytes([50, 46, 53])], [15, words([3]) + bytes([97, 0, 98]), bytes([97, 0, 98])]]
        tag = row[0]
        raw = row[1]
        out = row[2]
        constants = words([2]) + slice(image(entry_code(), [], [], bytes([]), []), 204, 216) + bytes([tag]) + raw
        load = bytes([17, 8]) + words([0, 1])
        append(vectors, ["constant-" + string(tag), frame(load + print_op() + ret_op(), 1, [[1, constants]]), out + bytes([10]), ""])
        if tag == 9
            append(vectors, ["overflow", frame(load + bytes([32, 48]) + words([0, 0, 1]) + ret_op(), 1, [[1, constants]]), bytes([]), string(bytes([111, 118, 101, 114, 102, 108, 111, 119]))])
    append(vectors, ["cast", frame(move_op() + bytes([160, 0]) + words([0, 15, 0]) + print_op() + ret_op(), 1, []), bytes([52, 50, 10]), ""])
    append(vectors, ["narrow-cast", frame(binary(32, 127, 1) + bytes([160, 0]) + words([0, 2, 0]) + ret_op(), 1, []), bytes([]), string(bytes([111, 117, 116, 32, 111, 102, 32, 114, 97, 110, 103, 101]))])
    append(vectors, ["negate", frame(move_op() + bytes([37, 0]) + words([0, 0]) + print_op() + ret_op(), 1, []), bytes([45, 52, 50, 10]), ""])
    append(vectors, ["positive", frame(move_op() + bytes([38, 0]) + words([0, 0]) + print_op() + ret_op(), 1, []), bytes([52, 50, 10]), ""])
    append(vectors, ["not", frame(binary(48, 1, 2) + bytes([54, 0]) + words([0, 0]) + print_op() + ret_op(), 1, []), bytes([116, 114, 117, 101, 10]), ""])
    append(vectors, ["reset", frame(move_op() + bytes([16, 0]) + words([0]) + entry_code(), 1, []), bytes([52, 50, 10]), ""])
    append(vectors, ["range", image(binary(34, 64, 2) + ret_op(), [], [], bytes([]), [[4, words([1, 0, 4294967295, 0, 1, 4294967294, 0, 0, 16, 2, 0])]]), bytes([]), string(bytes([111, 117, 116, 32, 111, 102, 32, 114, 97, 110, 103, 101]))])
    append(vectors, ["signed-overflow", frame(bytes([17, 8]) + words([0, 1]) + bytes([35, 48]) + words([0, 0, 4294967295]) + ret_op(), 1, [[1, words([2]) + slice(image(entry_code(), [], [], bytes([]), []), 204, 216) + bytes([5]) + bytes([0, 0, 0, 0, 0, 0, 0, 128])]]), bytes([]), string(bytes([111, 118, 101, 114, 102, 108, 111, 119]))])
    append(vectors, ["multi-print", frame(bytes([0, 0]) + move_op() + bytes([17, 12]) + words([1, 7]) + bytes([192, 0, 0, 0]) + words([0]) + bytes([2, 0]) + ret_op(), 2, []), bytes([52, 50, 32, 55, 10]), ""])
    error = bytes([144, 8]) + words([0, 18, 0]) + bytes([145, 0]) + words([0])
    append(vectors, ["error", frame(error, 1, []), bytes([]), string(bytes([117, 110, 99, 97, 117, 103, 104, 116, 32, 116, 104, 114, 111, 119, 58, 32, 60, 101, 110, 116, 114, 121, 62]))])
    return vectors


fn linked_vector(signature, module, exports, code)
    names = ["<entry>", "sample", "1.0.0", "twice"]
    pool = words([len(names)])
    for name in names
        pool = pool + bytes([15]) + words([len(name)]) + bytes(name)
    data = image(code, [], [[9, 1, words(signature)], [10, 1, words(module)],
                           [11, 1, words(exports)]], bytes([]), [[1, pool]])
    return slice(data, 0, 6) + bytes([2]) + slice(data, 7, len(data))

pub fn external_vector(signature, module, code)
    return linked_vector(signature, module, [1, 0, 3, 0], code)

pub fn linkage_vectors()
    sig = [1, 0, 5, 0]
    module = [1, 1, 2, 65536]
    exports = [1, 0, 3, 0]
    bad_call = bytes([178, 0]) + words([0, 0, 0]) + le(1, 2)
    load = bytes([176, 0]) + words([0, 1, 0])
    call = bytes([177, 0]) + words([0, 0, 0]) + le(0, 2)
    code = load + call + print_op() + ret_op()
    cases = [[true, linked_vector(sig, module, exports, code)]]
    for bad in [bytes([179, 12]) + words([0, 1]) + ret_op(),
        bad_call + ret_op(), bytes([178, 0]) + words([0, 1, 0]) + le(0, 2) + ret_op()]
        append(cases, [false, linked_vector(sig, module, exports, bad)])
    for bad in [[1, 1, 3, 4, 2, 5, 0], [1, 0, 5, 17], [1, 0, 19, 0],
        [1, 0, 4294967294, 0], [2, 0, 5, 0, 0, 5, 0]]
        append(cases, [false, linked_vector(bad, module, exports, code)])
    for bad in [[1, 1, 2, 1], [1, 1, 3, 65536]]
        append(cases, [false, linked_vector(sig, bad, exports, code)])
    for bad in [[0], [1, 1, 3, 0], [2, 0, 3, 0, 0, 3, 0]]
        append(cases, [false, linked_vector(sig, module, bad, code)])
    return cases

fn instruction(code, fields, mode, count)
    data = bytes([code, mode]) + words(fields)
    if count >= 0 { data = data + le(count, 2) }
    return data

fn show(base, count)
    return bytes([192, 0, 0, 0]) + words([base]) + le(count, 2)

fn number(slot, value)
    return instruction(17, [slot, value], 12, -1)

fn prepend(value, values)
    result = [value]
    for other in values { append(result, other) }
    return result

fn heap_program(main, methods, classes, types, bindings, globals)
    names = ["entry", "Counter", "count", "init", "next", "base", "Child", "defaults"]
    pool = words([len(names)])
    for name in names { pool = pool + bytes([15]) + words([len(name)]) + bytes(name) }
    tables = [[1, pool]]
    if len(classes) > 0
        append(tables, [2, types])
        append(tables, [5, classes])
    if len(globals) > 0 { append(tables, [3, globals]) }
    if len(bindings) == 0
        for i in 0..6 { append(bindings, [0, 0]) }
    functions = words([1 + len(methods), 0, 4294967295, 0, len(bindings), 4294967294, 0, 0, len(main)])
    for slot in bindings { functions = functions + words(slot) }
    code = main
    for method in methods
        slots = method[5]
        body = method[6]
        functions = functions + words([method[0], method[1], method[2] + method[3] * 65536,
                                       len(slots), method[4], 0, len(code), len(body)])
        for slot in slots { functions = functions + words([slot, 0]) }
        code = code + body
    append(tables, [4, functions])
    return image(code, [], [], bytes([]), tables)

fn add_methods(original, more)
    for method in more { append(original, method) }
    return original
fn heap_instances()
    vectors = []
    counter = words([1]) + bytes([1]) + words([0])
    types = words([1]) + counter
    classes = words([1, 1, 0, 1, 2, 5, 0, 3, 1, 2, 3])
    defaults = [7, 0, 9, 0, 4294967294, [256], instruction(99, [0, 2, 40], 12, -1) + ret_op()]
    initializer = [3, 0, 5, 0, 4294967294, [256, 0], instruction(98, [1, 0, 2], 0, -1) + instruction(32, [1, 1, 1], 48, -1) + instruction(99, [0, 2, 1], 0, -1) + ret_op()]
    bump = [4, 0, 1, 0, 5, [256, 0], slice(initializer[len(initializer) -1], 0, len(initializer[len(initializer) -1]) -2) + instruction(2, [1], 0, -1)]
    methods = [defaults, initializer, bump]
    create = instruction(96, [0, 0], 0, -1) + instruction(97, [1, 0, 0], 0, 0)
    invoke = instruction(81, [3, 1, 4, 0], 0, 0)
    test = instruction(17, [2, 1], 0, -1) + invoke + instruction(98, [4, 2, 2], 0, -1) + show(3, 2) + ret_op()
    wrapper_types = words([2]) + counter + words([6]) + bytes([1]) + words([1])
    wrapper_classes = words([2]) + slice(classes, 4, len(classes)) + words([6, 0, 1, 5, 256, 0, 0])
    wrap = create + instruction(96, [2, 1], 0, -1) + instruction(97, [3, 2, 0], 0, 0) + instruction(99, [3, 5, 1], 0, -1)
    step = instruction(102, [4, 3, 5], 0, -1) + instruction(81, [4294967295, 4, 4, 0], 0, 0)
    read = instruction(98, [4, 3, 5], 0, -1) + instruction(98, [5, 4, 2], 0, -1) + show(5, 1)
    append(vectors, ["borrow-field", heap_program(wrap + step + read + ret_op(), methods, wrapper_classes, wrapper_types, [], bytes([])), bytes([52, 50, 10]), ""])
    hold = instruction(103, [2, 1], 0, -1) + number(1, 0) + instruction(81, [3, 2, 4, 0], 0, 0)
    append(vectors, ["receiver-replaced", heap_program(create + hold + show(3, 1) + ret_op(), methods, classes, types, [], bytes([])), bytes([52, 50, 10]), ""])
    append(vectors, ["instance-copy", heap_program(create + test, methods, classes, types, [], bytes([])), bytes([52, 50, 32, 52, 49, 10]), ""])
    append(vectors, ["immutable-self", heap_program(create + invoke + ret_op(), methods, classes, types, [[0, 0], [0, 1], [0, 0], [0, 0]], bytes([])), bytes([]), string(bytes([105, 109, 109, 117, 116, 97, 98, 108, 101, 32, 105, 110, 115, 116, 97, 110, 99, 101]))])
    private = words([1, 1, 0, 1, 2, 5, 2, 3, 1, 2, 3])
    append(vectors, ["private", heap_program(create + test, methods, private, types, [], bytes([])), bytes([]), string(bytes([112, 114, 105, 118, 97, 116, 101, 32, 102, 105, 101, 108, 100]))])
    types = words([2]) + counter + words([6]) + bytes([1]) + words([1])
    classes = words([2]) + slice(classes, 4, len(classes)) + words([6, 1, 0, 0, 2, 4, 5])
    child_init = [3, 1, 5, 0, 4294967294, [257], instruction(100, [0, 0], 0, 0) + ret_op()]
    override = [4, 1, 1, 0, 5, [257, 0], instruction(101, [1, 0, 4, 0], 0, 0) + instruction(32, [1, 1, 1], 48, -1) + instruction(2, [1], 0, -1)]
    child = instruction(96, [0, 1], 0, -1) + slice(create, 10, len(create)) + test
    append(vectors, ["super", heap_program(child, add_methods(methods, [child_init, override]), classes, types, [], bytes([])), bytes([52, 51, 32, 52, 49, 10]), ""])
    bad = child_init
    bad[len(bad) - 1] = ret_op()
    append(vectors, ["missing-base", heap_program(child, add_methods(methods, [bad, override]), classes, types, [], bytes([])), bytes([]), string(bytes([98, 97, 115, 101, 32, 110, 111, 116, 32, 105, 110, 105, 116, 105, 97, 108, 105, 122, 101, 100]))])
    return vectors

pub fn heap_vectors()
    vectors = []
    alias = number(0, 10) + instruction(128, [1, 0], 0, -1)
    write = instruction(129, [1, 20], 12, -1)
    link = instruction(19, [0, 1], 0, -1)
    glob = words([1, 0, 0, 0])
    linked = alias + link + write + instruction(17, [2, 0], 4, -1)
    append(vectors, ["link-alias", heap_program(linked + show(0, 3) + ret_op(), [], bytes([]), bytes([]), [], glob), bytes([50, 48, 32, 50, 48, 32, 50, 48, 10]), ""])
    append(vectors, ["link-twice", heap_program(alias + link + link + ret_op(), [], bytes([]), bytes([]), [], glob), bytes([]), string(bytes([103, 108, 111, 98, 97, 108, 32, 97, 108, 114, 101, 97, 100, 121, 32, 105, 110, 105, 116, 105, 97, 108, 105, 122, 101, 100]))])
    rebound = alias + number(2, 7) + instruction(130, [1, 2], 0, -1) + write
    append(vectors, ["rebind", heap_program(rebound + show(0, 3) + ret_op(), [], bytes([]), bytes([]), [], bytes([])), bytes([49, 48, 32, 50, 48, 32, 50, 48, 10]), ""])
    append(vectors, ["cycle", heap_program(alias + instruction(130, [0, 1], 0, -1) + ret_op(), [], bytes([]), bytes([]), [], bytes([])), bytes([]), string(bytes([114, 101, 102, 101, 114, 101, 110, 99, 101, 32, 99, 121, 99, 108, 101]))])
    append(vectors, ["alias", heap_program(alias + write + show(0, 2) + ret_op(), [], bytes([]), bytes([]), [], bytes([])), bytes([50, 48, 32, 50, 48, 10]), ""])
    append(vectors, ["detach", heap_program(alias + instruction(16, [0], 0, -1) + number(0, 7) + write + show(0, 2) + ret_op(), [], bytes([]), bytes([]), [], bytes([])), bytes([55, 32, 50, 48, 10]), ""])
    append(vectors, ["replace", heap_program(alias + number(1, 7) + show(0, 2) + ret_op(), [], bytes([]), bytes([]), [], bytes([])), bytes([49, 48, 32, 55, 10]), ""])
    append(vectors, ["immutable", heap_program(alias + write + ret_op(), [], bytes([]), bytes([]), [[5, 1], [0, 0]], bytes([])), bytes([]), string(bytes([105, 109, 109, 117, 116, 97, 98, 108, 101]))])
    make = [1, 4294967295, 0, 1, 0, [2], instruction(3, [0], 0, -1)]
    call = number(0, 10) + instruction(80, [1, 1, 0], 0, 1)
    churn = number(2, 10000) + instruction(112, [3, 0], 0, 2) + instruction(33, [2, 2, 1], 48, -1) + instruction(52, [4, 2, 0], 48, -1) + instruction(65, [4, len(call) + 10], 0, -1)
    append(vectors, ["escape", heap_program(call + churn + write + show(1, 1) + ret_op(), [make], bytes([]), bytes([]), [], bytes([])), bytes([50, 48, 10]), ""])
    append(vectors, ["escape-type", heap_program(call + instruction(129, [1, 300], 12, -1) + ret_op(), [make], bytes([]), bytes([]), [], bytes([])), bytes([]), string(bytes([111, 117, 116, 32, 111, 102, 32, 114, 97, 110, 103, 101]))])
    items = number(0, 1) + number(1, 2) + instruction(112, [2, 0], 0, 2)
    copied = items + instruction(17, [3, 2], 0, -1) + instruction(116, [2, 3], 12, -1)
    append(vectors, ["list", heap_program(copied + instruction(115, [3, 1, 7], 60, -1) + show(2, 2) + ret_op(), [], bytes([]), bytes([]), [], bytes([])), bytes([91, 49, 44, 32, 50, 44, 32, 51, 93, 32, 91, 49, 44, 32, 55, 93, 10]), ""])
    append(vectors, ["index", heap_program(items + instruction(114, [0, 2, 1], 48, -1) + show(0, 1) + ret_op(), [], bytes([]), bytes([]), [], bytes([])), bytes([50, 10]), ""])
    append(vectors, ["bounds", heap_program(items + instruction(114, [0, 2, 2], 48, -1) + ret_op(), [], bytes([]), bytes([]), [], bytes([])), bytes([]), string(bytes([105, 110, 100, 101, 120, 32, 111, 117, 116, 32, 111, 102, 32, 114, 97, 110, 103, 101]))])
    update = instruction(128, [3, 2], 0, -1) + instruction(116, [3, 9], 12, -1)
    append(vectors, ["alias-list", heap_program(items + update + show(2, 1) + ret_op(), [], bytes([]), bytes([]), [], bytes([])), bytes([91, 49, 44, 32, 50, 44, 32, 57, 93, 10]), ""])
    ref = instruction(128, [3, 2], 0, -1)
    for row in [[120, [0, 9], 60, bytes([91, 57, 44, 32, 50, 93, 10])], [121, [9], 12, bytes([91, 49, 44, 32, 50, 44, 32, 57, 93, 10])]]
        code = row[0]
        args = row[1]
        mode = row[2]
        output = row[3]
        append(vectors, ["strict-" + string(code), heap_program(items + ref + instruction(code, prepend(3, args), mode, -1) + show(2, 1) + ret_op(), [], bytes([]), bytes([]), [], bytes([])), output, ""])
        append(vectors, ["non-alias-" + string(code), heap_program(items + instruction(code, prepend(2, args), mode, -1) + ret_op(), [], bytes([]), bytes([]), [], bytes([])), bytes([]), string(bytes([101, 120, 112, 101, 99, 116, 101, 100, 32, 114, 101, 102, 101, 114, 101, 110, 99, 101]))])
    append(vectors, ["legacy-put", heap_program(items + ref + instruction(115, [3, 0, 9], 60, -1) + show(2, 1) + ret_op(), [], bytes([]), bytes([]), [], bytes([])), bytes([91, 57, 44, 32, 50, 93, 10]), ""])
    pairs = instruction(17, [0, 2], 8, -1) + number(1, 9)
    mapping = pairs + instruction(113, [2, 0], 0, 2) + instruction(115, [2, 5, 8], 56, -1)
    keys = instruction(118, [3, 2], 0, -1) + instruction(117, [4, 2], 0, -1)
    append(vectors, ["keys", heap_program(mapping + keys + show(2, 3) + ret_op(), [], bytes([]), bytes([]), [], bytes([])), bytes([123, 99, 111, 117, 110, 116, 58, 32, 57, 44, 32, 98, 97, 115, 101, 58, 32, 56, 125, 32, 91, 99, 111, 117, 110, 116, 44, 32, 98, 97, 115, 101, 93, 32, 50, 10]), ""])
    append(vectors, ["duplicate-key", heap_program(pairs + instruction(17, [2, 0], 0, -1) + number(3, 2) + instruction(113, [4, 0], 0, 4) + ret_op(), [], bytes([]), bytes([]), [], bytes([])), bytes([]), string(bytes([100, 117, 112, 108, 105, 99, 97, 116, 101, 32, 107, 101, 121]))])
    strings = number(0, 42) + instruction(161, [1, 0], 0, -1) + instruction(162, [2, 2, 1], 8, -1)
    global_text = instruction(18, [0, 2], 0, -1) + instruction(16, [2], 0, -1) + instruction(17, [0, 0], 4, -1)
    append(vectors, ["global-string", heap_program(strings + global_text + show(0, 1) + ret_op(), [], bytes([]), bytes([]), [], words([1, 0, 15, 0])), bytes([99, 111, 117, 110, 116, 52, 50, 10]), ""])
    nested = strings + instruction(112, [3, 2], 0, 1) + instruction(16, [2], 0, -1) + instruction(161, [0, 3], 0, -1)
    append(vectors, ["nested", heap_program(nested + show(0, 1) + ret_op(), [], bytes([]), bytes([]), [], bytes([])), bytes([91, 99, 111, 117, 110, 116, 52, 50, 93, 10]), ""])
    for item in heap_instances() { append(vectors, item) }
    return vectors

pub fn heap_pressure()
    setup = number(0, 42) + instruction(128, [1, 0], 0, -1) + instruction(16, [0], 0, -1) + instruction(17, [2, 0], 8, -1) + (repeat(instruction(162, [2, 2, 2], 0, -1), 13)) + number(3, 2048)
    loop = instruction(162, [4, 2, 2], 0, -1) + instruction(33, [3, 3, 1], 48, -1) + instruction(52, [5, 3, 0], 48, -1) + instruction(65, [5, len(setup)], 0, -1)
    return heap_program(setup + loop + show(1, 1) + ret_op(), [], bytes([]), bytes([]), [], bytes([]))


pub fn packed_vectors()
    empty = [[9, 1, words([0])], [10, 1, words([0])], [11, 1, words([0])]]
    vectors = []
    for name in ["Packet", "bytes", "resource", "callable"]
        pool = words([2]) + bytes([15]) + words([7]) + bytes("<entry>") +
            bytes([15]) + words([len(name)]) + bytes(name)
        tables = [[1, pool], [2, words([1, 1]) + bytes([1]) + words([0])],
                  [5, words([1, 1, 0, 0, 0])]]
        data = image(ret_op(), [], empty, bytes([]), tables)
        diagnostic = "reserved type name"
        if name == "Packet" { diagnostic = "" }
        append(vectors, [name, slice(data, 0, 6) + bytes([2]) + slice(data, 7, len(data)), "", diagnostic])
    cast = bytes([160, 8]) + words([0, 26, 0])
    for op in [39, 162]
        code = cast + bytes([op, 0]) + words([0, 0, 0]) + print_op() + ret_op()
        data = image(code, [], empty, bytes([]), [])
        output = ""
        diagnostic = "expected strings"
        if op == 39
            output = "<bytes>\n"
            diagnostic = ""
        append(vectors, [string(op), slice(data, 0, 6) + bytes([2]) + slice(data, 7, len(data)), output, diagnostic])
    return vectors

fn load_function(target, kind, mode)
    return bytes([176, mode]) + words([0, kind, target])
fn call_function(dest, source, count, mode, base)
    return bytes([177, mode]) + words([dest, source, base]) + le(count, 2)

fn callable_image(main, tables, result, slot, flags, minor, arity, slots, handlers)
    body = bytes([2, 3]) + words([42])
    if result == 4294967294 { body = ret_op() }
    functions = words([2, 0, 4294967295, 0, slots, 4294967294, 0, 0, len(main), slot, flags]) +
        repeat(words([0, 0]), slots - 1) +
        words([1, 4294967295, arity * 65536, arity, result, 0, len(main), len(body)]) +
        repeat(words([0, 0]), arity)
    data = image(main, handlers, tables, body, [[4, functions]])
    return slice(data, 0, 6) + le(minor, 2) + slice(data, 8, len(data))

pub fn callable_vectors()
    tables = [[9, 1, words([0])], [10, 1, words([0])], [11, 1, words([0])]]
    load = load_function(1, 0, 0)
    call = call_function(0, 0, 0, 0, 0)
    ret = ret_op()
    valid = load + call + ret
    absent = 4294967295
    none_type = 4294967294
    vectors = [
        ["indirect result", callable_image(load + call + print_op() + ret, tables, 5, 0, 0, 2, 0, 1, []), "42\n"],
        ["discard none", callable_image(load + call_function(absent, 0, 0, 0, 0) + ret, tables, none_type, 20, 0, 2, 0, 1, []), ""]]
    guarded = load + call_function(1, 0, 0, 0, 0)
    handler = [words([0, len(load), len(guarded), len(guarded) + len(ret), 18, 0])]
    read = bytes([192, 0, 0, 0]) + words([1]) + le(1, 2)
    append(vectors, ["exception destination", callable_image(guarded + ret + read + ret, tables, 5, 0, 0, 2, 0, 2, handler)])
    append(vectors, ["uninitialized argument", callable_image(load + call_function(absent, 0, 1, 0, 1) + ret, tables, 5, 0, 0, 2, 1, 2, [])])
    for item in [["known integer", bytes([17, 12]) + words([0, 3]) + call + ret],
        ["entry", load_function(0, 0, 0) + ret], ["bad id", load_function(2, 0, 0) + ret],
        ["external", load_function(1, 1, 0) + ret], ["kind", load_function(1, 2, 0) + ret],
        ["destination mode", load_function(1, 0, 1) + ret], ["uninitialized", call + ret],
        ["bad source", call_function(0, 1, 0, 0, 0) + ret], ["immediate", call_function(0, 0, 0, 12, 0) + ret],
        ["window", load + call_function(0, 0, 2, 0, 0) + ret], ["truncated", load + slice(call, 0, len(call) - 1)],
        ["wrong arity", load + call_function(0, 0, 1, 0, 0) + ret]]
        append(vectors, [item[0], callable_image(item[1], tables, 5, 0, 0, 2, 0, 1, [])])
    for item in [["legacy opcode", valid, [], 5, 0, 0, 1], ["legacy descriptor", ret, [], 5, 20, 0, 1],
        ["descriptor", ret, tables, 5, 21, 0, 2], ["flags", ret, tables, 5, 0, 2, 2],
        ["missing", valid, [tables[0], tables[1]], 5, 0, 0, 2],
        ["optional", valid, [[9, 0, words([0])], tables[1], tables[2]], 5, 0, 0, 2],
        ["nonempty", valid, [[9, 1, words([1])], tables[1], tables[2]], 5, 0, 0, 2],
        ["trailing", valid, [tables[0], tables[1], [11, 1, words([0, 0])]], 5, 0, 0, 2],
        ["capture none", valid, tables, none_type, 0, 0, 2]]
        append(vectors, [item[0], callable_image(item[1], item[2], item[3], item[4], item[5], item[6], 0, 1, [])])
    return vectors

pub fn large_callable_image()
    padding = repeat(repeat(repeat(bytes([0]), 100), 100), 90)
    jump = bytes([64, 0]) + words([900006])
    raise = bytes([145, 2]) + words([0])
    first = len(jump) + len(padding)
    next = first + len(raise)
    handlers = [words([0, first, next, next, 18, 0])]
    tables = [[9, 1, words([0])], [10, 1, words([0])], [11, 1, words([0])]]
    return callable_image(jump + padding + raise + print_op() + ret_op(), tables, 5, 0, 0, 2, 0, 1, handlers)

fn file_profile(code, tables, minor)
    extra = []
    if minor == 2 { extra = [[9, 1, words([0])], [10, 1, words([0])], [11, 1, words([0])]] }
    data = image(code + ret_op(), [], extra, bytes([]), tables)
    return slice(data, 0, 6) + bytes([minor]) + slice(data, 7, len(data))

pub fn file_vectors()
    vectors = []
    for minor in [1, 2]
        for target in [16, 17, 24, 26, 27]
            code = bytes([160, 8]) + words([0, 26, 0]) + bytes([160, 0]) + words([0, target, 0])
            status = 1
            if minor == 2 and (target == 16 or target == 26) { status = 0 }
            append(vectors, [status, file_profile(code, [], minor)])
    for item in [[0, "IOError", 256, 40, 2], [1, "OtherError", 256, 40, 2],
        [1, "IOError", 18, 40, 2], [1, "IOError", 9999, 40, 2],
        [1, "IOError", 256, 56, 2], [1, "IOError", 256, 40, 1]]
        pool = words([4])
        for name in ["<entry>", item[1], "data", "x"]
            pool = pool + bytes([15]) + words([len(name)]) + bytes(name)
        types = words([1, 1]) + bytes([2]) + words([4294967295])
        code = bytes([196, item[3]]) + words([0, item[2], 2, 3])
        append(vectors, [item[0], file_profile(code, [[1, pool], [2, types]], item[4])])
    return vectors

pub fn signed_immediate_image()
    code = bytes([17, 12]) + words([0, 4294967295]) + ret_op()
    return image(code, [], [], bytes([]), [])

pub fn read_le(data, position, width)
    value = 0
    for i in 0..width { value = value * 256 + data[position + width - 1 - i] }
    return value
