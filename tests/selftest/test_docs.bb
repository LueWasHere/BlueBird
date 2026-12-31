from harness import invoke
from testenv import list_files
from testenv import run_process
from testenv import temp_dir
from testenv import temp_path
from testenv import close_temp
from testlib import assert_equal
from testlib import assert_true
from testlib import run_fixtures_or_fail
from testlib import test_case
from std.string import split
from std.string import trim
from std.string import find
from std.string import starts_with
from std.path import dirname
from std.path import basename

repo = trim(string(invoke(["pwd"], 0)["stdout"]))

fn pages()
    names = ["README.md", "bluebird/std/README.md", "docs/README.md", "docs/extensions/abi.md"]
    for section in ["getting-started", "tutorial", "language", "builtins", "stdlib", "cli"]
        for name in list_files("docs/" + section, ".md")
            append(names, "docs/" + section + "/" + name)
    return names

fn blocks(text, fence)
    result = []
    lines = split(text, "\n")
    i = 0
    while i < len(lines)
        if lines[i] == fence
            start = i
            block = ""
            i = i + 1
            while i < len(lines) and lines[i] != "```"
                block = block + lines[i] + "\n"
                i = i + 1
            assert_true(i < len(lines), "unterminated documentation fence")
            append(result, [start, i, block])
        i = i + 1
    return result

fn setup(name) { return temp_dir() }
fn teardown(fixture) { close_temp(fixture) }

fn run_in(root, args)
    result = run_process(args, root, 15000, 1048576)
    assert_true(not result["timed_out"], "documentation command timed out")
    assert_equal(result["exit_code"], 0, string(result["stderr"]))
    return result["stdout"]

fn run_examples(fixture)
    count = 0
    # Make a fresh directory per snippet, including its side effects.
    for page in pages()
        text = read_text(page)
        lines = split(text, "\n")
        for block in blocks(text, "```bluebird")
            location = page + ":" + string(block[0] + 1)
            i = block[1] + 1
            while i < len(lines) and trim(lines[i]) == "" { i = i + 1 }
            assert_true(i < len(lines) and lines[i] == "**Output**", location + " missing expected output")
            i = i + 1
            while i < len(lines) and trim(lines[i]) == "" { i = i + 1 }
            assert_true(i < len(lines) and lines[i] == "```text", location + " missing output fence")
            i = i + 1
            output = ""
            while i < len(lines) and lines[i] != "```"
                output = output + lines[i] + "\n"
                i = i + 1
            assert_true(i < len(lines), location + " missing closing output fence")
            for args in [[repo + "/build/bluebird", "main.bb"], [repo + "/build/bbvm", "main.bbc"]]
                work = temp_dir()
                try
                    root = temp_path(work)
                    source = block[2]
                    write_text(root + "/main.bb", source)
                    if find(source, "from geometry import") >= 0
                        write_text(root + "/geometry.bb", read_text("bluebird/examples/modules/geometry.bb"))
                    if args[1] == "main.bbc" { run_in(root, [repo + "/build/bluebird", "build", "main.bb"]) }
                    assert_equal(run_in(root, args), bytes(output), location)
                catch e: Error
                    close_temp(work)
                    throw e
                close_temp(work)
            count = count + 1
    assert_true(count > 0, "no runnable documentation examples")
    print(count, "documentation examples in source and bytecode modes")

fn sdk_sources(fixture)
    examples = blocks(read_text("docs/extensions/README.md"), "```bluebird")
    files = ["main.bb", "vector/vector.bbi", "vector/vector.bb"]
    assert_equal(len(examples), len(files), "SDK documentation block count")
    for i in 0..len(files)
        assert_equal(examples[i][2], read_text("bluebird/examples/vector/" + files[i]), "SDK snippet mismatch")

fn library_signatures(fixture)
    imports = ""
    calls = ""
    index = read_text("docs/stdlib/README.md")
    for module in list_files("bluebird/std", ".bb")
        page = split(module, ".bb")[0] + ".md"
        text = read_text("docs/stdlib/" + page)
        for line in split(read_text("bluebird/std/" + module), "\n")
            if starts_with(line, "pub fn ")
                signature = split(line, "pub fn ")[1]
                name = split(signature, "(")[0]
                if module == "collections.bb" and contains(["get","has_key","keys","values","items","sum_from"],name)
                    imports = imports + "from std.collections import " + name + "\n"
                if module == "string.bb" and name == "repr" { imports = imports + "from std.string import repr\n" }
                # Exercise each declaration with its documented import policy. Use
                # check so the dummy arguments never perform any I/O.
                params = split(split(signature,"(")[1],")")[0]
                args = ""
                if len(params) > 0
                    for param in split(params,",")
                        if len(args) > 0 { args = args + "," }
                        args = args + "0"
                calls = calls + name + "(" + args + ")\n"
                heading = "## " + name + "\n"
                assert_true(find(index, "(" + page + "#" + name + ")") >= 0, "missing stdlib index entry")
                assert_true(find(text, heading + "\n`" + signature + "`") >= 0, "signature differs: " + name)
                section = split(split(text, heading)[1], "\n## ")[0]
                assert_true(len(blocks(section, "```bluebird")) > 0, "missing stdlib example: " + name)
    path = temp_path(fixture) + "/defaults.bb"
    write_text(path,imports + calls)
    invoke(["build/bluebird","check",path],0)

fn local_links(fixture)
    for page in pages()
        pieces = split(read_text(page), "`")
        prose = ""
        for i in 0..len(pieces)
            if i % 2 == 0 { prose = prose + pieces[i] }
        links = split(prose, "](")
        for i in 1..len(links)
            end = find(links[i], ")")
            if end < 1 { continue }
            token = split(links[i], ")")[0]
            if find(token, " ") >= 0 or find(token, "\n") >= 0 or find(token, "://") >= 0 or starts_with(token, "#")
                continue
            path = dirname(page) + "/" + split(token, "#")[0]
            invoke(["test", "-e", path], 0)

run_fixtures_or_fail([test_case("documentation examples", run_examples),
    test_case("SDK snippets", sdk_sources), test_case("stdlib signatures", library_signatures),
    test_case("documentation links", local_links)], "", setup, teardown)
