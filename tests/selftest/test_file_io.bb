from harness import invoke
from testenv import run_process
from testenv import temp_dir
from testenv import temp_path
from testenv import close_temp
from testlib import assert_equal
from testlib import assert_true
from testlib import assert_binary_fixture
from testlib import write_binary_fixture
from testlib import test_case
from testlib import run_fixtures_or_fail
from bbvm_vectors import file_vectors
from std.string import trim
from std.string import find

repo = trim(string(invoke(["pwd"], 0)["stdout"]))

fn setup(name) { return temp_dir() }
fn teardown(fixture) { close_temp(fixture) }

fn checked(exe, args, root, stress, limits)
    cmd = ["env", "-u", "BLUEBIRD_STDLIB", "-u", "BBVM_GC_STRESS"]
    if stress { append(cmd, "BBVM_GC_STRESS=1") }
    if len(limits) > 0
        for item in ["sh", "-ec", limits + "; exec \"$@\"", "file-limits"] { append(cmd, item) }
    append(cmd, repo + "/build/" + exe)
    for arg in args { append(cmd, arg) }
    result = run_process(cmd, root, 120000, 1048576)
    assert_true(not result["timed_out"], "file I/O command timed out")
    assert_equal(result["exit_code"], 0, string(result["stderr"]))
    assert_equal(len(result["stderr"]), 0, string(result["stderr"]))
    return string(result["stdout"])

fn check(fixture, code, output, expected, large, limited, stress, size_limit)
    root = temp_path(fixture)
    source = root + "/main.bb"
    image = root + "/main.bbc"
    write_text(source, code)
    checked("bluebird", ["check", source], root, stress, "")
    checked("bluebird", ["build", source, "--release", "--strip"], root, stress, "")
    checked("bluebird", ["verify", image], root, stress, "")
    assert_true(find(checked("bluebird", ["disasm", image], root, stress, ""), "OPEN_FILE") >= 0, "OPEN_FILE missing")
    invoke(["test", "!", "-e", root + "/data"], 0)
    limits = ""
    if limited { limits = "ulimit -n 64" }
    if size_limit { limits = "ulimit -c 0; ulimit -f 8" }
    for item in [["bluebird", source], ["bluebird", image], ["bbvm", image]]
        work = temp_dir()
        try
            path = temp_path(work)
            if large
                f = open(path + "/data", "wb")
                f.seek(16777216)
                f.write(bytes("end"))
                f.close()
            assert_equal(checked(item[0], ["--no-native", item[1]], path, stress, limits), output, string(item))
            if len(expected) != 0 { assert_binary_fixture(path + "/data", expected[0], 1048576) }
        catch error
            close_temp(work)
            throw error
        close_temp(work)

fn verifier_vectors(fixture)
    root = temp_path(fixture)
    path = root + "/file.bbc"
    for item in file_vectors()
        write_binary_fixture(path, item[1])
        invoke([repo + "/build/bluebird", "verify", path], item[0])
        invoke(["test", "!", "-e", root + "/data"], 0)

fn fill_bytes(octet, count)
    values = []
    for i in 0..count { append(values, octet) }
    return bytes(values)

fn case_shortcuts_collect_before_retry(fixture)
    check(fixture, "fn temporary()\n" +
        "    f = open(\"data\", \"a\")\n" +
        "    f.write(\".\")\n" +
        "for i in 0..61\n" +
        "    temporary()\n" +
        "print(len(read_text(\"data\")))",
        "61\n", [bytes(".............................................................")], false, true, false, false)
    check(fixture, "fn temporary()\n" +
        "    f = open(\"data\", \"a\")\n" +
        "    f.write(\".\")\n" +
        "for i in 0..61\n" +
        "    temporary()\n" +
        "write_text(\"data\", \"fresh\")",
        "", [bytes("fresh")], false, true, false, false)
    check(fixture, "fn temporary()\n" +
        "    f = open(\"data\", \"a\")\n" +
        "    f.write(\".\")\n" +
        "for i in 0..61\n" +
        "    temporary()\n" +
        "append_text(\"data\", \"!\")",
        "", [bytes(".............................................................!")], false, true, false, false)

fn case_bytes_require_binary_mode(fixture)
    check(fixture, "f = open(\"data\", \"w+\")\n" +
        "try { f.write(bytes(\"x\")) }\n" +
        "catch e: IOError { print(e.type) }\n" +
        "try { f.read_bytes() }\n" +
        "catch e: IOError { print(e.type) }\n" +
        "f.close()",
        "IOError\n" +
        "IOError\n", [bytes("")], false, false, true, false)

fn case_packed_bytes(fixture)
    check(fixture, "f = open(\"data\", \"w+b\")\n" +
        "f.write(bytes([0, 255, 65]))\n" +
        "f.seek(0)\n" +
        "block: bytes = f.read_bytes(2)\n" +
        "print(len(block), block[0], block[1])\n" +
        "print(f.read_bytes(1) == bytes(\"A\"), len(f.read_bytes(1)))\n" +
        "f.seek(0)\n" +
        "print(f.read(3)[1])\n" +
        "f.close()",
        "2 0 255\n" +
        "true 0\n" +
        "255\n", [bytes([0]) + bytes([255, 65])], false, false, true, false)

fn case_live_handles_survive_retry(fixture)
    check(fixture, "files = []\n" +
        "for i in 0..61\n" +
        "    append(files, open(\"data\", \"a\"))\n" +
        "try { write_text(\"data\", \"wrong\") }\n" +
        "catch e: IOError { print(e.type) }\n" +
        "writer = files[0]\nwriter.write(\"alive\")\n" +
        "for f in files\n" +
        "    f.close()\n" +
        "print(read_text(\"data\"))",
        "IOError\n" +
        "alive\n", [bytes("alive")], false, true, true, false)

fn case_size_limit(fixture)
    check(fixture, "f = open(\"data\", \"w\")\n" +
        "f.seek(4095)\n" +
        "try { f.write(\"ab\") }\n" +
        "catch e: IOError { print(e.type, f.tell()) }\n" +
        "f.close()\n" +
        "print(\"continued\")",
        "IOError 4096\n" +
        "continued\n", [fill_bytes(0, 4095) + bytes([97])], false, false, true, true)
    check(fixture, "f = open(\"data\", \"w\")\n" +
        "f.seek(4095)\n" +
        "try { f.truncate(4097) }\n" +
        "catch e: IOError { print(e.type, f.tell()) }\n" +
        "f.close()\n" +
        "print(\"continued\")",
        "IOError 4095\n" +
        "continued\n", [bytes("")], false, false, true, true)

fn case_shortcut_size_limit(fixture)
    check(fixture, "try { print(read_text(\"missing/unique.bb\")) }\n" +
        "catch e: IOError { print(find(e.message, \"missing/unique.bb\") >= 0) }\n" +
        "try { write_text(\"missing/unique.bb\", \"x\") }\n" +
        "catch e: IOError { print(find(e.message, \"cannot write file: missing/unique.bb:\") >= 0) }",
        "true\ntrue\n", [], false, false, true, false)
    check(fixture, "f = open(\"data\", \"w\")\n" +
        "f.write(\"A\")\nf.truncate(4096)\n" +
        "f.close()\n" +
        "try { append_text(\"data\", \"x\") }\n" +
        "catch e: IOError { print(e.type) }\n" +
        "try { write_text(\"data\", read_text(\"data\") + \"x\") }\n" +
        "catch e: IOError { print(e.type) }\n" +
        "print(len(read_text(\"data\")), read_text(\"data\")[0])",
        "IOError\n" +
        "IOError\n" +
        "4096 A\n", [bytes("A") + fill_bytes(0, 4095)], false, false, true, true)

fn case_read_limits(fixture)
    check(fixture, "f = open(\"data\", \"rb\")\n" +
        "try { f.read(1048577) }\n" +
        "catch e: IOError { print(e.type, f.tell()) }\n" +
        "print(len(f.read(1048576)))\n" +
        "f.seek(16777216)\n" +
        "print(f.read(1048577), f.read())\n" +
        "f.close()",
        "IOError 0\n" +
        "1048576\n" +
        "[101, 110, 100] []\n", [], true, false, true, false)

fn case_text(fixture)
    check(fixture, "f = open(\"data\", \"w+\")\n" +
        "print(f.write(\"one\\ntwo\"))\n" +
        "f.flush()\n" +
        "print(f.tell())\n" +
        "f.seek(0)\n" +
        "print(len(f.readline()), f.readline(), len(f.readline()))\n" +
        "f.seek(-3, 2)\n" +
        "f.write(\"six\")\n" +
        "f.seek(0)\n" +
        "print(f.read(3))\n" +
        "f.truncate()\n" +
        "f.close()\n" +
        "print(read_text(\"data\"))",
        "7\n" +
        "7\n" +
        "4 two 0\n" +
        "one\n" +
        "one\n", [bytes("one")], false, false, true, false)

fn case_bytes(fixture)
    check(fixture, "from std.io import open\n" +
        "f = open(\"data\", \"x+b\")\n" +
        "print(f.write([0, 255, Uint8(128), 10, 65]))\n" +
        "f.seek(0)\n" +
        "print(f.readline(), f.read(1), f.read(0), f.read(2))\n" +
        "f.seek(1)\n" +
        "f.write([254])\n" +
        "f.truncate(4)\n" +
        "f.close()\n" +
        "g = open(\"data\", \"rb\")\n" +
        "print(g.read())\n" +
        "g.close()",
        "5\n" +
        "[0, 255, 128, 10] [65] [] []\n" +
        "[0, 254, 128, 10]\n", [bytes([0]) + bytes([254, 128, 10])], false, false, true, false)

fn case_shared(fixture)
    check(fixture, "fn make() { return open(\"data\", \"r+\") }\n" +
        "write_text(\"data\", \"abc\")\n" +
        "f = make()\n" +
        "g = f\n" +
        "print(f.read(1), g.tell())\n" +
        "g.seek(1, 1)\n" +
        "print(f.read())\n" +
        "g.close()\n" +
        "f.close()\n" +
        "try { f.read(1) }\n" +
        "catch e: IOError { print(e.type) }",
        "a 1\n" +
        "c\n" +
        "IOError\n", [], false, false, true, false)

fn case_append(fixture)
    check(fixture, "write_text(\"data\", \"abc\")\n" +
        "f = open(\"data\", \"a+\")\n" +
        "f.seek(0)\n" +
        "f.write(\"d\")\n" +
        "f.seek(0)\n" +
        "print(f.read())\n" +
        "f.close()",
        "abcd\n", [bytes("abcd")], false, false, true, false)

fn dispatch_errors(fixture)
    code = "f = open(\"data\",\"w\")\n" +
           "try { f.typo() } catch e: IOError { print(e.message) }\n" +
           "try { f.tell(1) } catch e: IOError { print(e.message) }\nf.close()\n"
    check(fixture,code,"unknown file operation\nwrong argument count for file operation\n",[],false,false,true,false)

fn case_errors(fixture)
    cases = ["open(\"missing\", \"r\")", "open(\".\", \"w\")", "open(\"data\", \"x\")",
        "open(\"data\", \"rbb\")", "open(\"data\", \"\")", "open(\"data\", \"rw\")",
        "open(\"\", \"w\")", "f.write(\"text\")", "f.write([1, -1])", "f.write([256])",
        "f.write([true])", "f.read(1)", "f.seek(-1)", "f.seek(0, 3)", "f.truncate(-1)",
        "g.write(\"x\")", "g.read(-1)", "g.truncate(0)"]
    source = "f = open(\"data\", \"wb\")\ng = open(\"data\", \"r\")\n"
    expected = ""
    for expression in cases
        source = source + "try { " + expression + " }\ncatch e: IOError { print(e.type) }\n"
        expected = expected + "IOError\n"
    check(fixture, source + "f.close()\ng.close()", expected, [bytes([])], false, false, true, false)

fn case_stream(fixture)
    check(fixture, "f = open(\"data\", \"rb\")\n" +
        "total = 0\n" +
        "while true\n" +
        "    chunk = f.read(65536)\n" +
        "    if len(chunk) == 0 { break }\n" +
        "    total = total + len(chunk)\n" +
        "print(total)\n" +
        "f.seek(-3, 2)\n" +
        "print(f.read(4))\n" +
        "f.close()",
        "16777219\n" +
        "[101, 110, 100]\n", [], true, false, true, false)

fn case_line_boundary(fixture)
    check(fixture, "f = open(\"data\", \"wt+\")\n" +
        "f.write(\"abc\\r\\nlast\")\n" +
        "f.seek(0)\n" +
        "print(f.readline(2), f.tell(), len(f.readline()), f.tell())\n" +
        "print(f.read(0) == \"\", f.read(50), f.read() == \"\")\n" +
        "f.close()",
        "ab 2 3 5\n" +
        "true last true\n", [], false, false, true, false)

fn case_no_gc_stress(fixture)
    check(fixture, "fn temporary()\n" +
        "    f = open(\"data\", \"a\")\n" +
        "    f.write(\"a\")\n" +
        "for i in 0..150\n" +
        "    temporary()\n" +
        "print(len(read_text(\"data\")))",
        "150\n", [], false, true, false, false)

fn case_collection_after_throw(fixture)
    check(fixture, "fn fail()\n" +
        "    f = open(\"data\", \"a\")\n" +
        "    f.write(\".\")\n" +
        "    throw IOError(\"done\")\n" +
        "for i in 0..150\n" +
        "    try { fail() }\n" +
        "    catch e: IOError { continue }\n" +
        "print(len(read_text(\"data\")))",
        "150\n", [bytes("..........................................................................." +
        "...........................................................................")], false, true, true, false)

fn virtual_file(fixture)
    info = invoke(["stat", "-c", "%s", "/proc/version"], 0)
    assert_equal(trim(string(info["stdout"])), "0", "proc entry reports zero size")
    content = invoke(["cat", "/proc/version"], 0)["stdout"]
    assert_true(len(content) > 8, "proc entry has content")
    prefix = []
    for i in 0..8 { append(prefix, content[i]) }
    first = 0
    while first < len(content) and content[first] != 10 { first = first + 1 }
    if first < len(content) { first = first + 1 }
    output = string(prefix) + "\n8\n" + string(first) + " 0\n" + string(len(content)) + "\n"
    check(fixture, "f = open(\"/proc/version\", \"rb\")\nprint(f.read(8))\nprint(f.tell())\nf.seek(0)\n" +
        "print(len(f.readline()), len(f.read(1)))\nf.close()\nprint(len(read_text(\"/proc/version\")))\n",
        output, [], false, false, true, false)

run_fixtures_or_fail([test_case("verifier vectors", verifier_vectors),
    test_case("virtual file", virtual_file),
    test_case("shortcuts collect before retry", case_shortcuts_collect_before_retry),
    test_case("bytes require binary mode", case_bytes_require_binary_mode),
    test_case("packed bytes", case_packed_bytes),
    test_case("live handles survive retry", case_live_handles_survive_retry),
    test_case("size limit", case_size_limit),
    test_case("shortcut size limit", case_shortcut_size_limit),
    test_case("read limits", case_read_limits),
    test_case("text", case_text),
    test_case("bytes", case_bytes),
    test_case("shared", case_shared),
    test_case("append", case_append),
    test_case("errors", case_errors),
    test_case("file dispatch errors", dispatch_errors),
    test_case("stream", case_stream),
    test_case("line boundary", case_line_boundary),
    test_case("no gc stress", case_no_gc_stress),
    test_case("collection after throw", case_collection_after_throw)], "", setup, teardown)
