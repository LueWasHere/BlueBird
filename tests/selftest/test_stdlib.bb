from harness import invoke
from testenv import run_process
from testenv import temp_dir
from testenv import temp_path
from testenv import close_temp
from testenv import list_files
from testlib import assert_true
from testlib import assert_equal
from testlib import assert_binary_fixture
from testlib import write_binary_fixture
from testlib import test_case
from testlib import run_fixtures_or_fail
from std.string import trim
from std.string import find

repo = trim(string(invoke(["pwd"], 0)["stdout"]))

fn setup(name) { return temp_dir() }
fn teardown(fixture) { close_temp(fixture) }

fn command(root, exe, args, override, error, stress)
    cmd = ["env", "-u", "BLUEBIRD_STDLIB"]
    if len(override) > 0 { append(cmd, "BLUEBIRD_STDLIB=" + override) }
    if stress { append(cmd, "BBVM_GC_STRESS=1") }
    append(cmd, repo + "/build/" + exe)
    for item in args { append(cmd, item) }
    result = run_process(cmd, root, 10000, 1048576)
    assert_true(not result["timed_out"], "stdlib process timed out")
    code = 0
    if len(error) > 0 { code = 1 }
    assert_equal(result["exit_code"], code, string(result["stderr"]))
    if code == 1 { assert_true(find(string(result["stderr"]), error) >= 0, "missing stdlib diagnostic: " + error) }
    return result["stdout"]

fn both(fixture, program, expected, override)
    root = temp_path(fixture)
    app = root + "/app.bb"
    write_text(app, program)
    assert_equal(command(root, "bluebird", [app], override, "", false), bytes(expected), "source output")
    command(root, "bluebird", ["build", app, "--strip"], override, "", false)
    invoke(["rm", "--", app], 0)
    assert_equal(command(root, "bbvm", [root + "/app.bbc"], root + "/missing", "", false), bytes(expected), "BBC output")

fn defaults(fixture)
    both(fixture, "write_text(\"data\", join(reverse(split(trim(\" blue bird \"), \" \")), \"-\"))\n" +
        "append_text(\"data\", \"!\")\nprint(read_text(\"data\"), gcd(54, 24), basename(" +
        "\"/tmp/test\"))\nprint(sum([1, 2]), clamp(8, 2, 3), min(1, 2), max(3, 4))\np" +
        "rint(count([1, 2], 1), contains([1], 1), find(\"blue\", \"l\"))\nprint(starts" +
        "_with(\"blue\", \"b\"), ends_with(\"bird\", \"rd\"), join_path(dirname(\"/ab/c\")," +
        " \"d\"))\n", "bird-blue! 6 test\n3 3 1 4\n1 true 1\ntrue true /ab/d\n", "")

fn math(fixture)
    both(fixture, "from std.math import sign\nfrom std.math import lcm\n" +
        "print(min(1, 2.5), max(3.25, 2), clamp(2.25, 0, 2))\n" +
        "print(min(\"ant\", \"ants\"), max(\"cat\", \"bat\"))\n" +
        "print(sign(-0.25), sign(0), sign(Uint16(2)), lcm(-4, 6), lcm(0, 0))\n",
        "1 3.25 2\nant cat\n-1 0 1 12 0\n", "")
    both(fixture, "from std.math import gcd\nfrom std.math import clamp\nfrom std.math import" +
        " min\nfrom std.math import max\nprint(gcd(-54, 24), gcd(0, 0), gcd(0, -8))" +
        "\nprint(min(1, 2), max(-2, 5), clamp(12, 0, 8), clamp(-3, 0, 8), clamp(3," +
        " 0, 8))\ntry { print(clamp(1, 3, 2)) }\ncatch e { print(e) }\n", "6 0 8\n1 5 8 0 3\ninvalid clamp bounds\n", "")

fn string_operations(fixture)
    both(fixture, "from std.string import replace\nfrom std.string import repeat\n" +
        "from std.string import upper\nfrom std.string import lower\nfrom std.string import slice_text\n" +
        "sample = repeat(\"Ab\", 20000)\nprint(len(replace(sample, \"Ab\", \"z\")), slice_text(sample, 0, 4))\n" +
        "print(lower(\"ÉABC!\"), upper(\"aßb\"), trim(string(bytes([11, 120, 12]))))\n" +
        "try { print(slice_text(sample, -1, 2)) }\ncatch e: ValueError { print(e.type) }\n",
        "20000 AbAb\nÉabc! AßB x\nValueError\n", "")
    both(fixture, "from std.string import starts_with\nfrom std.string import ends_with\nfrom" +
        " std.string import find\nfrom std.string import trim\nfrom std.string impo" +
        "rt split\nfrom std.string import join\nprint(starts_with(\"blue\", \"bl\"), en" +
        "ds_with(\"bird\", \"rd\"), starts_with(\"\", \"x\"))\nprint(find(\"aab\", \"ab\"), fi" +
        "nd(\"éx\", \"x\"), find(\"\", \"\"), find(\"abc\", \"z\"))\nprint(trim(\"  \\tblue bird" +
        "\\n \"), len(trim(\" \\r\")))\nprint(join(split(\"::a::::b::\", \"::\"), \"|\"), len" +
        "(split(\"\", \",\")), len(join([], \",\")))\ntry { print(split(\"a\", \"\")) }\ncatc" +
        "h e { print(e) }\n", "true true false\n1 2 0 -1\nblue bird 0\n|a||b| 1 0\nempty separator\n", "")

fn collections(fixture)
    both(fixture, "from std.collections import reverse\nfrom std.collections import sum\nfrom" +
        " std.collections import contains\nfrom std.collections import count\nxs = " +
        "[1, 2, 2]\nprint(reverse(xs), xs, reverse([]))\nprint(sum(xs), sum([]), co" +
        "unt(xs, 2), contains(xs, 3), contains(xs, 1))\n", "[2, 2, 1] [1, 2, 2] []\n5 0 2 false true\n", "")

fn path(fixture)
    both(fixture, "from std.path import basename\nfrom std.path import dirname\nfrom std.path" +
        " import join_path\nprint(basename(\"/tmp/bird.bb\"), dirname(\"/tmp/bird.bb\"" +
        "), dirname(\"bird.bb\"))\nprint(join_path(\"/a\", \"b\"), join_path(\"a/\", \"b\")," +
        " join_path(\"a\", \"/b\"))\nprint(dirname(\"/file\"), basename(\"a/b/\"), dirname" +
        "(\"a/b/\"))\n", "bird.bb /tmp .\n/a/b a/b /b\n/ b a\n", "")

fn integer_limits(fixture)
    both(fixture, "from std.math import gcd\nprint(gcd(-9223372036854775808, -1))\ntry { prin" +
        "t(gcd(0, -9223372036854775808)) }\ncatch e: ValueError { print(e.type) }\n", "1\nValueError\n", "")

fn defaults_in_dependency(fixture)
    write_text(temp_path(fixture) + "/helper.bb", "pub fn clean(x) { return trim(x) }")
    both(fixture, "from helper import clean\nfrom std.math import gcd\nprint(clean(\" ok \"), gcd(4,6), max(1,3))",
         "ok 2 3\n", "")

fn local_priority(fixture)
    root = temp_path(fixture)
    write_text(root + "/other.bb", "pub fn sum(x) { return 42 }")
    both(fixture, "from other import sum\nfn gcd(a, b) { return a + b }\nprint(gcd(5, 6), sum([]), len(\"trim\"))\n",
         "11 42 4\n", root + "/missing")

fn lazy_loading(fixture)
    lib = temp_path(fixture) + "/lib"
    invoke(["mkdir", lib], 0)
    write_text(lib + "/math.bb", "pub fn gcd(a,b) { return 77 }")
    both(fixture, "print(gcd(4, 2))", "77\n", lib)

fn method_is_not_library_call(fixture)
    both(fixture, "class Box\n    fn trim() { return 7 }\nbox = Box()\nprint(box.trim())\n", "7\n", temp_path(fixture) + "/missing")

fn private_helper(fixture)
    root = temp_path(fixture)
    app = root + "/app.bb"
    write_text(app, "print(trim(\" x \"), space(\" \"))")
    command(root, "bluebird", ["check", app], "", "undefined function 'space'", false)

fn intrinsic_private(fixture)
    root = temp_path(fixture)
    app = root + "/app.bb"
    write_text(app, "print(__read_file(\"data\"))")
    command(root, "bluebird", ["check", app], "", "undefined function", false)

fn local_module_priority(fixture)
    root = temp_path(fixture)
    write_text(root + "/math.bb", "pub fn local() { return 99 }\n")
    both(fixture, "from math import local\nfrom std.math import gcd\nprint(local(), gcd(6,9))", "99 3\n", "")

fn override(fixture)
    lib = temp_path(fixture) + "/lib"
    invoke(["mkdir", lib], 0)
    write_text(lib + "/demo.bb", "pub fn custom() { return 17 }")
    both(fixture, "from std.demo import custom\nprint(custom())", "17\n", lib)

fn io(fixture)
    root = temp_path(fixture)
    app = root + "/app.bb"
    source = "from std.io import write_text\nfrom std.io import append_text\nfrom std.io import read_text\n" +
             "write_text(\"data\", \"\")\nprint(len(read_text(\"data\")))\nwrite_text(\"data\", \"blue\")\n" +
             "append_text(\"data\", \"bird\")\nprint(read_text(\"data\"))\n" +
             "try { print(read_text(\"missing\")) }\ncatch e: IOError { print(e.type) }\n" +
             "try { write_text(\"missing-dir/data\", \"bad\") }\ncatch e: IOError { print(e.type) }\n"
    write_text(app, source)
    command(root, "bluebird", ["check", app], "", "", false)
    command(root, "bluebird", ["build", app], "", "", false)
    for name in list_files(root, "")
        assert_true(name != "data", "file I/O happened before execution")
    for launch in [["bluebird", app], ["bluebird", root + "/app.bbc"], ["bbvm", root + "/app.bbc"]]
        assert_equal(command(root, launch[0], [launch[1]], "", "", true),
                     bytes("0\nbluebird\nIOError\nIOError\n"), "file I/O output")
        assert_binary_fixture(root + "/data", bytes("bluebird"), 8)

fn binary_roundtrip(fixture)
    root = temp_path(fixture)
    payload = bytes([120, 0, 121, 255, 10])
    for i in 0..10 { payload = payload + payload }
    write_binary_fixture(root + "/bytes", payload)
    both(fixture, "from std.io import read_text\nfrom std.io import write_text\n" +
         "write_text(\"copy\", read_text(\"bytes\"))\ntry { print(read_text(read_text(\"bytes\"))) }\n" +
         "catch e: IOError { print(e.type) }\n", "IOError\n", "")
    assert_binary_fixture(root + "/copy", payload, len(payload))

fn file_bound(fixture)
    f = open(temp_path(fixture) + "/huge", "wb")
    f.truncate(16777217)
    f.close()
    both(fixture, "from std.io import read_text\ntry { print(len(read_text(\"huge\"))) }\n" +
         "catch e: IOError { print(e.type) }\n", "IOError\n", "")

fn invalid_import(fixture)
    root = temp_path(fixture)
    app = root + "/app.bb"
    for name in ["std.missing", "std.", "std.math.more", "std..math"]
        write_text(app, "from " + name + " import gcd")
        reason = "expected"
        if name == "std.missing" { reason = "missing module" }
        command(root, "bluebird", ["check", app], "", reason, false)

run_fixtures_or_fail([test_case("defaults", defaults), test_case("dependency defaults", defaults_in_dependency),
    test_case("local priority", local_priority), test_case("lazy loading", lazy_loading),
    test_case("method names", method_is_not_library_call), test_case("private helper", private_helper),
    test_case("math", math), test_case("strings", string_operations), test_case("local modules", local_module_priority),
    test_case("override", override), test_case("file I/O", io), test_case("binary round trip", binary_roundtrip),
    test_case("private intrinsic", intrinsic_private), test_case("collections", collections), test_case("paths", path),
    test_case("file bound", file_bound), test_case("integer limits", integer_limits),
    test_case("invalid imports", invalid_import)], "", setup, teardown)
