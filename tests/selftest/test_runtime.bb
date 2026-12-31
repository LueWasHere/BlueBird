from testenv import temp_dir
from testenv import temp_path
from testenv import close_temp
from testenv import run_process
from testlib import assert_equal
from testlib import assert_true
from testlib import test_case
from testlib import run_fixtures_or_fail
from harness import invoke
from harness import expect_output
from harness import expect_diagnostic
from std.string import split
from std.string import starts_with

fn setup(name) { return temp_dir() }
fn teardown(fixture) { close_temp(fixture) }

fn repeat_text(text, count)
    result = ""
    while count > 0
        if count % 2 == 1 { result = result + text }
        count = count / 2
        if count > 0 { text = text + text }
    return result

fn program(fixture, source)
    path = temp_path(fixture) + "/stress.bb"
    write_text(path, source)
    return path

fn execute(fixture, source, output)
    expect_output(["build/bluebird", program(fixture, source)], output)

fn independent_layouts(fixture)
    source = ""
    for index in 0..4
        body = ""
        for i in 0..100 { body = body + f"v{i} = n + {i}\n" }
        tail = ""
        if index > 0 { tail = f" + f{index - 1}(n + 1)" }
        source = source + f"fn f{index}(n) " + "{\n" + body + "return v99" + tail + "\n}\n"
    execute(fixture, source + "print(f3(1))", "406\n")

fn disjoint_scopes(fixture)
    statements = repeat_text("if true { local_value = 1; sum = sum + local_value }\n", 4400)
    execute(fixture, "fn test_slots() {\nsum = 0\n" + statements + "return sum\n}\nprint(test_slots())", "4400\n")

fn large_class_set(fixture)
    lines = []
    for i in 0..300
        append(lines, f"class Shape{i}" + " { value = 7; fn get() { return this.value } }")
    execute(fixture, join(lines, "\n") + "\nprint(Shape299().get())", "7\n")

fn straight_line_slots(fixture)
    declarations = []
    for i in 0..3400 { append(declarations, f"v{i} = {i}") }
    body = repeat_text("v0 = v0 + 1\n", 55000)
    execute(fixture, "fn wide_block() {\n" + join(declarations, "\n") + "\n" +
            body + "return v0 + v3399\n}\nprint(wide_block())", "58399\n")

fn wide_frames(fixture)
    body = ""
    for i in 0..320 { body = body + f"x{i} = {i}\n" }
    execute(fixture, body + "fn wide(n) {\n" + body + "return n + x319\n}\nprint(wide(1), x319)", "320 319\n")

fn many_functions(fixture)
    names = []
    args = []
    source = ""
    for i in 0..300
        append(names, f"p{i}")
        append(args, string(i))
        source = source + f"fn f{i} " + "{ return " + string(i) + " }\n"
    source = source + "fn last(" + join(names, ", ") + ") { return p299 }\n"
    execute(fixture, source + "print(f298(), last(" + join(args, ", ") + "))", "298 299\n")

fn long_expression(fixture)
    path = program(fixture, "print(1" + repeat_text("+1", 29999) + ")")
    expect_diagnostic(["build/bluebird", path], "expression too deep")

fn large_source(fixture)
    execute(fixture, "#" + repeat_text("a", 1048576) + "\nprint(42)", "42\n")

fn large_instructions(fixture)
    execute(fixture, "fn big(x) { if true {\n" + repeat_text("x=x+1\n", 4200) +
            "} else { return 0 }\nreturn x }\nprint(big(1))", "4201\n")

fn memory_limit(fixture)
    path = program(fixture, "x = 0\n" + repeat_text("x = x + 1\n", 120000))
    expect_diagnostic(["prlimit", "--as=67108864:67108864", "--", "build/bluebird", path], "error: out of memory")

fn long_branch_chain(fixture)
    execute(fixture, "if false {}\n" + repeat_text("elif false {}\n", 10000) +
            "elif true { print(42) } else { print(0) }", "42\n")

fn large_input_diagnostic(fixture)
    path = program(fixture, repeat_text("# padding\n", 10000) + "print(missing)\n")
    expect_diagnostic(["build/bluebird", path], path + ":10001:7: error: undefined variable")

fn peak(values, start, end)
    result = 0
    for i in start..end
        if values[i] > result { result = values[i] }
    return result

fn scope_heap(fixture)
    for exit in ["", "break", "continue", "throw ValueError(\"stop\")"]
        body = "x: string = repeat(\"x\",131072)\n        " + exit
        block = "    for i in 0..1\n        " + body + "\n"
        if starts_with(exit,"throw")
            block = "    try\n        " + body + "\n    catch e {}\n"
        source = "fn run()\n" + repeat_text(block,8) + "    for j in 0..100\n        y = string(j)+\"!\"\nrun()\n"
        path = program(fixture,source)
        result = invoke(["env","BBVM_GC_STRESS=1","BLUEBIRD_GC_STATS=1","build/bluebird",path],0)
        lines = split(string(result["stderr"]),"\n")
        assert_true(len(lines) > 2,"missing heap measurements")
        last = split(lines[len(lines)-2]," ")
        assert_true(int64(split(last[1],"=")[1]) < 131072,"expired local retained after " + exit)

fn unwind_and_heap(fixture)
    path = program(fixture, read_text("tests/stress/unwind.bb"))
    result = invoke(["env", "BLUEBIRD_GC_STATS=1", "build/bluebird", path], 0)
    assert_equal(result["stdout"], bytes("[alive!, alias, still here]\n"), "unexpected unwind output")
    live = []
    lines = split(string(result["stderr"]), "\n")
    for i in 0..len(lines) - 1
        parts = split(lines[i], " ")
        assert_true(len(parts) == 3 and parts[0] == "gc" and starts_with(parts[1], "live=") and
                    starts_with(parts[2], "freed="), "invalid GC trace")
        current = int64(split(parts[1], "=")[1])
        freed = int64(split(parts[2], "=")[1])
        assert_true(current >= 0 and freed > 0, "invalid GC counts")
        append(live, current)
    count = len(live)
    assert_true(count >= 100, "too few collections")
    assert_true(peak(live, 10, count) < 32768, "live heap grew beyond the limit")
    assert_true(peak(live, count - 30, count) <= peak(live, 10, 40) + 4096, "live heap did not stabilize")
    print(f"GC: {count} collections, peak {peak(live, 0, count)} live bytes after sweep")

cases = [test_case("wide straight-line block", straight_line_slots),
    test_case("disjoint lexical scopes", disjoint_scopes),
    test_case("many class layouts", large_class_set), test_case("independent layouts", independent_layouts), test_case("wide frames", wide_frames),
    test_case("many functions and parameters", many_functions), test_case("long expression", long_expression),
    test_case("large source", large_source), test_case("large instruction stream", large_instructions),
    test_case("long branch chain", long_branch_chain), test_case("large input diagnostic", large_input_diagnostic),
    test_case("scope heap", scope_heap),
    test_case("unwind and live heap", unwind_and_heap)]
environment = run_process(["printenv", "BB_SANITIZED"], "", 1000, 1024)
if environment["exit_code"] != 0
    append(cases, test_case("address space limit", memory_limit))
else
    print("SKIP address space limit under ASan")
run_fixtures_or_fail(cases, "", setup, teardown)
