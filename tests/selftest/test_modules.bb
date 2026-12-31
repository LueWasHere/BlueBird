from harness import expect_output
from harness import expect_diagnostic
from harness import invoke
from testenv import temp_dir
from testenv import temp_path
from testenv import close_temp
from testenv import list_files
from testlib import assert_true
from testlib import test_case
from testlib import run_fixtures_or_fail

fn setup(name)
    fixture = temp_dir()
    write_text(temp_path(fixture) + "/base.bb", "fn hidden(x) { return x + 1 }\npub fn inc(x) { return hidden(x) }\n")
    return fixture

fn teardown(fixture) { close_temp(fixture) }

fn example(fixture)
    expect_output(["build/bluebird", "bluebird/examples/modules/main.bb"], "25\n")

fn diamond(fixture)
    root = temp_path(fixture)
    for pair in [["left", 2], ["right", 3]]
        name = pair[0]
        delta = string(pair[1])
        source = "from base import inc\nfn hidden(x) { return inc(x) + " + delta + " }\n"
        source = source + "pub fn " + name + "(x)\n    return hidden(x)\nfn main() { print(999) }\n"
        write_text(root + "/" + name + ".bb", source)
    app = root + "/app.bb"
    write_text(app, "from left import left\nfrom right import right\nfn hidden(x) { return x }\nprint(left(10) + right(10) + hidden(1))\n")
    invoke(["build/bluebird", "check", app], 0)
    trace = invoke(["build/bluebird","check","--trace-imports",app],0)
    assert_true(find(string(trace["stderr"]),root + "/base.bb") >= 0,"missing resolved module")
    expect_output(["build/bluebird", app], "28\n")
    for mode in ["--embed-source", "--strip", "--no-source-map"]
        invoke(["build/bluebird", "build", app, mode, "-o", root + "/" + mode + ".bbc"], 0)
    for name in list_files(root, ".bb")
        invoke(["rm", "--", root + "/" + name], 0)
    for image in list_files(root, ".bbc")
        expect_output(["build/bbvm", root + "/" + image], "28\n")

fn selective_imports(fixture)
    root = temp_path(fixture)
    app = root + "/app.bb"
    write_text(root + "/ops.bb", "priv fn add(x) { return x + 1 }\npub fn step(x: int32) -> int32 { return add(x) }\n" + "pub fn twice(x) { return step(step(x)) }\n")
    write_text(app, "from ops import step\nfrom ops import twice\nprint(twice(step(2)))\n")
    expect_output(["build/bluebird", app], "5\n")
    write_text(app, "from ops import step\nprint(twice(2))\n")
    expect_diagnostic(["build/bluebird", "check", app], "undefined function")
    write_text(app, "from ops import step\nprint(step('bad'))\n")
    expect_diagnostic(["build/bluebird", app], "ops.bb:2")

fn transitive_names(fixture)
    root = temp_path(fixture)
    write_text(root + "/middle.bb", "from base import inc\npub fn run(x) { return inc(x) }\n")
    write_text(root + "/app.bb", "from middle import inc\n")
    expect_diagnostic(["build/bluebird", "check", root + "/app.bb"], "does not export")

fn import_errors(fixture)
    root = temp_path(fixture)
    app = root + "/app.bb"
    write_text(root + "/cycle.bb", "from app import f\n")
    write_text(root + "/other.bb", "pub fn inc(x) { return x }\n")
    write_text(root + "/side.bb", "print(42)\n")
    cases = [
        ["from missing import f", "missing module"],
        ["from cycle import f", "cyclic import"],
        ["from base import hidden", "does not export"],
        ["from base import inc\nprint(hidden(1))", "undefined function"],
        ["from base import inc\nfrom other import inc", "duplicate import"],
        ["from base import inc\nfn inc(x) { return x }", "duplicate function"],
        ["from side import x", "only declare functions"],
        ["from base import", "expected"]]
    for pair in cases
        write_text(app, pair[0] + "\n")
        expect_diagnostic(["build/bluebird", "check", app], pair[1])

fn locations_and_output(fixture)
    root = temp_path(fixture)
    app = root + "/app.bb"
    base = root + "/base.bb"
    write_text(app, "from base import inc\nprint(inc(1))\n")
    expect_diagnostic(["build/bluebird", "build", app, "-o", base], "distinct")
    write_text(base, "pub fn inc(x) { return unknown(x) }\n")
    expect_diagnostic(["build/bluebird", "check", app], "base.bb:1")
    write_text(base, "pub fn inc(x) { return x / 0 }\n")
    expect_diagnostic(["build/bluebird", app], "base.bb:1")
    invoke(["build/bluebird", "build", app], 0)
    expect_diagnostic(["build/bbvm", root + "/app.bbc"], "base.bb:1")

run_fixtures_or_fail([test_case("local module example", example), test_case("diamond imports", diamond),
    test_case("selective imports", selective_imports), test_case("transitive imports", transitive_names),
    test_case("module failure diagnostics", import_errors), test_case("module source locations", locations_and_output)],
    "", setup, teardown)
