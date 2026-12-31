from harness import invoke
from loopback_harness import run_client
from testenv import run_process
from testenv import temp_dir
from testenv import temp_path
from testenv import close_temp
from testlib import assert_binary_fixture
from testlib import assert_equal
from testlib import assert_true
from testlib import read_binary_fixture
from testlib import write_binary_fixture
from testlib import run_fixtures_or_fail
from testlib import test_case
from std.string import find
from std.string import split
from std.string import trim

repo = trim(string(invoke(["pwd"], 0)["stdout"]))
bbpkg = repo + "/build/bbpkg"
bluebird = repo + "/build/bluebird"
bbvm = repo + "/build/bbvm"
fixture_bin = repo + "/build/bbpkg-http-fixture"

fn setup(name) { return temp_dir() }
fn teardown(fixture) { close_temp(fixture) }

fn run_cmd(root, args, expected_code)
    result = run_process(args, root, 15000, 1048576)
    assert_true(not result["timed_out"], "command timed out: " + string(args))
    if expected_code >= 0
        assert_equal(result["exit_code"], expected_code,
            string(args) + " stderr=" + string(result["stderr"]))
    else
        assert_true(result["exit_code"] > 0 and result["exit_code"] < 126,
            "expected failure: " + string(args))
    return result

fn contains(text, needle, expected)
    assert_equal(find(text, needle) >= 0, expected, "expected '" + needle + "' in:\n" + text)

fn make_pure_module(root, name, version, multiplier)
    dir = root + "/" + name
    invoke(["mkdir", "-p", dir], 0)
    write_text(dir + "/bluebird.toml",
        "format = 1\n\n[module]\nname = \"" + name + "\"\nversion = \"" + version +
        "\"\ninterface = \"" + name + ".bbi\"\nsource = \"" + name + ".bb\"\n")
    write_text(dir + "/" + name + ".bbi",
        "pub fn scale(x: int64) -> int64\n")
    write_text(dir + "/" + name + ".bb",
        "pub fn scale(x: int64) -> int64\n    return x * " + string(multiplier) + "\n")
    return dir

fn make_mixed_module(root, name, version)
    dir = root + "/" + name
    invoke(["mkdir", "-p", dir], 0)
    target = trim(string(run_cmd(root, [bluebird, "sdk", "--target"], 0)["stdout"]))
    write_text(dir + "/bluebird.toml",
        "format = 1\n\n[module]\nname = \"" + name + "\"\nversion = \"" + version +
        "\"\ninterface = \"" + name + ".bbi\"\nsource = \"" + name + ".bb\"\n" +
        "\n[native]\nabi = \"0.1\"\nfunctions = [\"double_c\"]\n" +
        "\n[native.targets]\n" + target + " = \"" + name + ".so\"\n")
    write_text(dir + "/" + name + ".bbi",
        "pub fn double_c(x: int64) -> int64\npub fn report(x: int64) -> string\n")
    write_text(dir + "/" + name + ".bb",
        "pub fn report(x: int64) -> string\n    return f\"c={double_c(x)}\"\n")
    write_text(dir + "/provider.c",
        "#include \"exports.h\"\n" +
        "static const BBApi *api;\n" +
        "static BBStatus bb_impl_double_c(BBContext *ctx) {\n" +
        "    BBHandle a, r; int64_t v = 0;\n" +
        "    if (api->arg(ctx, 0, &a) || api->as_i64(ctx, a, &v)) return BB_PANIC;\n" +
        "    if (api->integer(ctx, v * 2, &r)) return BB_PANIC;\n" +
        "    return api->result(ctx, r);\n" +
        "}\n" +
        "BBStatus bb_module_init_v1(const BBApi *table, BBModule *module) {\n" +
        "    if (!bb_compatible(table)) return BB_PANIC;\n" +
        "    api = table;\n" +
        "    return bb_register_exports(table, module, NULL, NULL);\n" +
        "}\n")
    gen = run_cmd(root, [bluebird, "sdk", "generate", dir], 0)
    write_text(dir + "/exports.h", string(gen["stdout"]))
    run_cmd(root, ["cc", "-std=c17", "-fPIC", "-shared", "-Wl,-z,defs",
        "-I" + repo + "/include", "-I" + dir, dir + "/provider.c", "-o", dir + "/" + name + ".so"], 0)
    invoke(["rm", "-f", dir + "/provider.c", dir + "/exports.h"], 0)
    return dir

fn extract_field(text, prefix)
    for line in split(text, "\n")
        if find(line, prefix) == 0
            return trim(split(line, prefix)[1])
    assert_true(false, "missing field: " + prefix)
    return ""

fn cli_usage_and_init(fixture)
    root = temp_path(fixture)
    help = run_cmd(root, [bbpkg, "--help"], 0)
    contains(string(help["stdout"]), "Usage: bbpkg", true)
    ver = run_cmd(root, [bbpkg, "--version"], 0)
    contains(string(ver["stdout"]), "bbpkg", true)
    for bad in [[bbpkg], [bbpkg, "--unknown"], [bbpkg, "bogus"], [bbpkg, "pack"], [bbpkg, "inspect"],
                [bbpkg, "add"], [bbpkg, "add", "--path", "a", "--archive", "b.bbpkg"],
                [bbpkg, "remove"]]
        run_cmd(root, bad, 2)

    proj = root + "/app"
    invoke(["mkdir", "-p", proj], 0)
    run_cmd(root, [bbpkg, "init", proj, "--name", "demo_app"], 0)
    text = read_text(proj + "/bbpkg.toml")
    contains(text, "format = 1", true)
    contains(text, "name = \"demo_app\"", true)
    contains(text, "module_root = \".bbpkg/modules\"", true)
    # Second init refuses to overwrite existing manifest.
    again = run_cmd(root, [bbpkg, "init", proj], 1)
    contains(string(again["stderr"]), "already exists", true)

fn pack_and_inspect_determinism(fixture)
    root = temp_path(fixture)
    dir = make_pure_module(root, "mathx", "1.2.3", 3)
    bad = make_pure_module(root, "mismatch", "1.0.0", 2)
    write_text(bad + "/mismatch.bb", "pub fn scale(x: string) -> string { return x }\n")
    rejected = run_cmd(root, [bbpkg,"pack",bad,"--check","-o",root + "/bad.bbpkg"],1)
    contains(string(rejected["stderr"]),"conflicting definition",true)
    invoke(["test","!","-e",root + "/bad.bbpkg"],0)
    # Untracked stray files must not be packed into the archive.
    write_text(dir + "/stray.txt", "ignore me\n")
    run_cmd(root, [bbpkg, "pack", dir, "--check", "-o", root + "/a.bbpkg"], 0)
    run_cmd(root, [bbpkg, "pack", dir, "-o", root + "/b.bbpkg"], 0)
    first = read_binary_fixture(root + "/a.bbpkg", 1048576)
    assert_binary_fixture(root + "/b.bbpkg", first, 1048576)

    info = run_cmd(root, [bbpkg, "inspect", root + "/a.bbpkg"], 0)
    out = string(info["stdout"])
    contains(out, "module: mathx 1.2.3", true)
    contains(out, "mathx/bluebird.toml", true)
    contains(out, "mathx/mathx.bbi", true)
    contains(out, "mathx/mathx.bb", true)
    contains(out, "stray.txt", false)
    sha = extract_field(out, "sha256: ")
    assert_equal(len(sha), 64, "archive sha256 length")

    # Tampered byte must fail inspect (CRC-32 mismatch).
    bad = list(first)
    bad[len(bad) - 25] = (bad[len(bad) - 25] + 1) % 256
    write_binary_fixture(root + "/bad.bbpkg", bytes(bad))
    run_cmd(root, [bbpkg, "inspect", root + "/bad.bbpkg"], 1)

fn install_verify_and_run_parity(fixture)
    root = temp_path(fixture)
    pure_dir = make_pure_module(root + "/vendor", "mathx", "1.0.0", 7)
    mixed_dir = make_mixed_module(root + "/vendor", "mixmod", "0.4.0")
    run_cmd(root, [bbpkg, "pack", mixed_dir, "-o", root + "/vendor/mixmod-0.4.0.bbpkg"], 0)
    info = run_cmd(root, [bbpkg, "inspect", root + "/vendor/mixmod-0.4.0.bbpkg"], 0)
    archive_sha = extract_field(string(info["stdout"]), "sha256: ")

    proj = root + "/project"
    invoke(["mkdir", "-p", proj], 0)
    write_text(proj + "/bbpkg.toml",
        "format = 1\n\n[project]\nname = \"consumer\"\nversion = \"0.1.0\"\n" +
        "\n[dependencies.mathx]\nversion = \"1.0.0\"\npath = \"../vendor/mathx\"\n" +
        "\n[dependencies.mixmod]\nversion = \"0.4.0\"\narchive = \"../vendor/mixmod-0.4.0.bbpkg\"\n" +
        "sha256 = \"" + archive_sha + "\"\n")

    run_cmd(proj, [bbpkg, "install"], 0)
    run_cmd(proj, [bbpkg, "verify"], 0)
    listed = run_cmd(proj, [bbpkg, "list"], 0)
    contains(string(listed["stdout"]), "mathx 1.0.0", true)
    contains(string(listed["stdout"]), "mixmod 0.4.0", true)
    lock_text = read_text(proj + "/bbpkg.lock")
    contains(lock_text, "[package.mathx]", true)
    contains(lock_text, "[package.mixmod]", true)
    contains(lock_text, archive_sha, true)

    write_text(proj + "/main.bb",
        "from mathx import scale\nfrom mixmod import report\n" +
        "print(scale(6), report(21))\n")

    # Without --module-root, non-sibling installed packages must NOT resolve implicitly.
    missing = run_cmd(proj, [bluebird, "main.bb"], 1)
    contains(string(missing["stderr"]), "missing module", true)

    # Check, direct source run, compiled image via bluebird, and standalone bbvm must all match.
    run_cmd(proj, [bluebird, "check", "--module-root", ".bbpkg/modules", "main.bb"], 0)
    direct = run_cmd(proj, [bluebird, "--module-root", ".bbpkg/modules", "main.bb"], 0)
    assert_equal(string(direct["stdout"]), "42 c=42\n", "direct source run")
    run_cmd(proj, [bluebird, "build", "--module-root", ".bbpkg/modules", "main.bb", "-o", "main.bbc"], 0)
    img_bb = run_cmd(proj, [bluebird, "--module-root", ".bbpkg/modules", "main.bbc"], 0)
    assert_equal(string(img_bb["stdout"]), "42 c=42\n", "bluebird image run")
    img_vm = run_cmd(proj, [bbvm, "--module-root", ".bbpkg/modules", "main.bbc"], 0)
    assert_equal(string(img_vm["stdout"]), "42 c=42\n", "bbvm image run")

    # --no-native rejects native dependencies across all runners.
    for args in [[bluebird, "--no-native", "--module-root", ".bbpkg/modules", "main.bb"],
                 [bluebird, "--no-native", "--module-root", ".bbpkg/modules", "main.bbc"],
                 [bbvm, "--no-native", "--module-root", ".bbpkg/modules", "main.bbc"]]
        denied = run_cmd(proj, args, 1)
        contains(string(denied["stderr"]), "native", true)

    # Sibling module takes precedence over --module-root.
    write_text(proj + "/mathx.bb", "pub fn scale(x: int64) -> int64\n    return x + 100\n")
    override = run_cmd(proj, [bluebird, "--module-root", ".bbpkg/modules", "main.bb"], 0)
    assert_equal(string(override["stdout"]), "106 c=42\n", "sibling precedence")

fn frozen_tamper_and_update(fixture)
    root = temp_path(fixture)
    pure_dir = make_pure_module(root + "/vendor", "mathx", "1.0.0", 2)
    proj = root + "/project"
    invoke(["mkdir", "-p", proj], 0)
    write_text(proj + "/bbpkg.toml",
        "format = 1\n\n[project]\nname = \"app\"\nversion = \"0.1.0\"\n" +
        "\n[dependencies.mathx]\nversion = \"1.0.0\"\npath = \"../vendor/mathx\"\n")

    # --frozen without bbpkg.lock fails.
    run_cmd(proj, [bbpkg, "install", "--frozen"], 1)
    run_cmd(proj, [bbpkg, "install"], 0)
    run_cmd(proj, [bbpkg, "install", "--frozen"], 0)

    # Tampering an installed file fails verify.
    write_text(proj + "/.bbpkg/modules/mathx/mathx.bb",
        "pub fn scale(x: int64) -> int64\n    return x * 999\n")
    tampered = run_cmd(proj, [bbpkg, "verify"], 1)
    contains(string(tampered["stderr"]), "digest mismatch", true)

    # Reinstalling restores clean state.
    run_cmd(proj, [bbpkg, "install", "--frozen"], 0)
    run_cmd(proj, [bbpkg, "verify"], 0)

    # Extra stray file inside installed package fails verify.
    write_text(proj + "/.bbpkg/modules/mathx/extra.bb", "print(1)\n")
    run_cmd(proj, [bbpkg, "verify"], 1)
    invoke(["rm", "-f", proj + "/.bbpkg/modules/mathx/extra.bb"], 0)

    # Extra untracked directory inside module_root fails verify.
    invoke(["mkdir", "-p", proj + "/.bbpkg/modules/rogue"], 0)
    run_cmd(proj, [bbpkg, "verify"], 1)
    invoke(["rm", "-rf", proj + "/.bbpkg/modules/rogue"], 0)
    run_cmd(proj, [bbpkg, "verify"], 0)

    # Upstream path mutation fails --frozen install, succeeds with update.
    write_text(pure_dir + "/mathx.bb",
        "pub fn scale(x: int64) -> int64\n    return x * 5\n")
    run_cmd(proj, [bbpkg, "install", "--frozen"], 1)
    run_cmd(proj, [bbpkg, "update"], 0)
    run_cmd(proj, [bbpkg, "verify"], 0)
    write_text(proj + "/main.bb", "from mathx import scale\nprint(scale(4))\n")
    out = run_cmd(proj, [bluebird, "--module-root", ".bbpkg/modules", "main.bb"], 0)
    assert_equal(string(out["stdout"]), "20\n", "updated package")

fn loopback_http_and_https_fetch(fixture)
    root = temp_path(fixture)
    make_pure_module(root + "/vendor", "remmod", "0.2.0", 9)
    archive = root + "/payload.bbpkg"
    run_cmd(root, [bbpkg, "pack", root + "/vendor/remmod", "-o", archive], 0)
    info = run_cmd(root, [bbpkg, "inspect", archive], 0)
    sha = extract_field(string(info["stdout"]), "sha256: ")

    # Generate loopback TLS certificate for localhost.
    cert = run_cmd(root, ["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2",
        "-subj", "/CN=localhost", "-addext", "subjectAltName=DNS:localhost",
        "-keyout", "key.pem", "-out", "ca.pem"], 0)
    assert_equal(cert["exit_code"], 0, "cert generation")

    # 1. Plain HTTP + chunked HTTP.
    for mode in ["http", "chunked"]
        proj = root + "/proj_" + mode
        invoke(["mkdir", "-p", proj], 0)
        write_text(proj + "/bbpkg.toml.in",
            "format = 1\n\n[project]\nname = \"netapp\"\nversion = \"0.1.0\"\n" +
            "\n[dependencies.remmod]\nversion = \"0.2.0\"\n" +
            "url = \"http://127.0.0.1:__PORT__/remmod-0.2.0.bbpkg\"\n" +
            "sha256 = \"" + sha + "\"\n")
        res = run_client(root, fixture_bin, mode + ":" + archive,
            ["env", "BBPKG_BIN=" + bbpkg, "sh", "-c",
             "set -eu; port=$(cat port); cd \"" + proj + "\"; " +
             "sed \"s/__PORT__/$port/g\" bbpkg.toml.in > bbpkg.toml; " +
             "exec \"$BBPKG_BIN\" install"])
        assert_equal(res["exit_code"], 0, mode + ": " + string(res["stderr"]) + read_text(root + "/peer.stderr"))
        run_cmd(proj, [bbpkg, "verify"], 0)
        # --offline succeeds once materialized and locked.
        run_cmd(proj, [bbpkg, "install", "--offline", "--frozen"], 0)
        write_text(proj + "/main.bb", "from remmod import scale\nprint(scale(5))\n")
        ran = run_cmd(proj, [bluebird, "--module-root", ".bbpkg/modules", "main.bb"], 0)
        assert_equal(string(ran["stdout"]), "45\n", mode + " run")

    # 2. HTTPS with explicit ca_bundle succeeds.
    proj_tls = root + "/proj_https"
    invoke(["mkdir", "-p", proj_tls], 0)
    write_text(proj_tls + "/bbpkg.toml.in",
        "format = 1\n\n[project]\nname = \"tlsapp\"\nversion = \"0.1.0\"\n" +
        "\n[dependencies.remmod]\nversion = \"0.2.0\"\n" +
        "url = \"https://localhost:__PORT__/remmod-0.2.0.bbpkg\"\n" +
        "sha256 = \"" + sha + "\"\n" +
        "ca_bundle = \"../ca.pem\"\n")
    res_tls = run_client(root, fixture_bin, "https:" + archive,
        ["env", "BBPKG_BIN=" + bbpkg, "sh", "-c",
         "set -eu; port=$(cat port); cd \"" + proj_tls + "\"; " +
         "sed \"s/__PORT__/$port/g\" bbpkg.toml.in > bbpkg.toml; " +
         "exec \"$BBPKG_BIN\" install"])
    assert_equal(res_tls["exit_code"], 0, "https: " + string(res_tls["stderr"]) + read_text(root + "/peer.stderr"))
    run_cmd(proj_tls, [bbpkg, "verify"], 0)

    # 3. HTTPS hostname mismatch (127.0.0.1 vs DNS:localhost) is rejected.
    proj_bad = root + "/proj_badhost"
    invoke(["mkdir", "-p", proj_bad], 0)
    write_text(proj_bad + "/bbpkg.toml.in",
        "format = 1\n\n[project]\nname = \"badhost\"\nversion = \"0.1.0\"\n" +
        "\n[dependencies.remmod]\nversion = \"0.2.0\"\n" +
        "url = \"https://127.0.0.1:__PORT__/remmod-0.2.0.bbpkg\"\n" +
        "ca_bundle = \"../ca.pem\"\n")
    res_bad = run_client(root, fixture_bin, "https_reject",
        ["env", "BBPKG_BIN=" + bbpkg, "sh", "-c",
         "set -eu; port=$(cat port); cd \"" + proj_bad + "\"; " +
         "sed \"s/__PORT__/$port/g\" bbpkg.toml.in > bbpkg.toml; " +
         "! \"$BBPKG_BIN\" install"])
    assert_equal(res_bad["exit_code"], 0, "https hostname mismatch must fail")

    # 4. Offline mode rejects uncached url dependency.
    proj_off = root + "/proj_offline"
    invoke(["mkdir", "-p", proj_off], 0)
    write_text(proj_off + "/bbpkg.toml",
        "format = 1\n\n[project]\nname = \"offapp\"\nversion = \"0.1.0\"\n" +
        "\n[dependencies.remmod]\nversion = \"0.2.0\"\n" +
        "url = \"http://127.0.0.1:1/remmod-0.2.0.bbpkg\"\n")
    off_res = run_cmd(proj_off, [bbpkg, "install", "--offline"], 1)
    contains(string(off_res["stderr"]), "offline", true)

    # 5. HTTP 404, 302 redirect, and timeout are rejected.
    for fail_mode in ["status404", "redirect", "slow"]
        proj_f = root + "/proj_" + fail_mode
        invoke(["mkdir", "-p", proj_f], 0)
        write_text(proj_f + "/bbpkg.toml.in",
            "format = 1\n\n[project]\nname = \"failapp\"\nversion = \"0.1.0\"\n" +
            "\n[dependencies.remmod]\nversion = \"0.2.0\"\n" +
            "url = \"http://127.0.0.1:__PORT__/remmod-0.2.0.bbpkg\"\n")
        res_f = run_client(root, fixture_bin, fail_mode,
            ["env", "BBPKG_BIN=" + bbpkg, "BBPKG_TIMEOUT_MS=200", "sh", "-c",
             "set -eu; port=$(cat port); cd \"" + proj_f + "\"; " +
             "sed \"s/__PORT__/$port/g\" bbpkg.toml.in > bbpkg.toml; " +
             "! \"$BBPKG_BIN\" install"])
        assert_equal(res_f["exit_code"], 0, fail_mode + " must fail")

fn add_and_remove_cli(fixture)
    root = temp_path(fixture)
    make_pure_module(root + "/vendor", "mathx", "1.0.0", 4)
    make_pure_module(root + "/vendor", "geom", "2.1.0", 8)
    make_pure_module(root + "/vendor", "netmod", "0.5.0", 11)
    run_cmd(root, [bbpkg, "pack", root + "/vendor/geom", "-o", root + "/vendor/geom-2.1.0.bbpkg"], 0)
    run_cmd(root, [bbpkg, "pack", root + "/vendor/netmod", "-o", root + "/payload.bbpkg"], 0)

    cert = run_cmd(root, ["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2",
        "-subj", "/CN=localhost", "-addext", "subjectAltName=DNS:localhost",
        "-keyout", "key.pem", "-out", "ca.pem"], 0)
    assert_equal(cert["exit_code"], 0, "cert generation")

    proj = root + "/app"
    invoke(["mkdir", "-p", proj], 0)
    run_cmd(proj, [bbpkg, "init", "--name", "cli_app"], 0)

    # 1. Add local path dependency (pinned with --pin).
    run_cmd(proj, [bbpkg, "add", "--path", "../vendor/mathx", "--pin"], 0)
    manifest = read_text(proj + "/bbpkg.toml")
    contains(manifest, "[dependencies.mathx]", true)
    contains(manifest, "version = \"1.0.0\"", true)
    contains(manifest, "path = \"../vendor/mathx\"", true)
    contains(manifest, "sha256 = \"", true)
    run_cmd(proj, [bbpkg, "verify"], 0)

    # Duplicate add must fail cleanly without corrupting bbpkg.toml.
    dup = run_cmd(proj, [bbpkg, "add", "--path", "../vendor/mathx"], 1)
    contains(string(dup["stderr"]), "already exists", true)

    # 2. Add local archive dependency (automatically infers version + archive sha256).
    run_cmd(proj, [bbpkg, "add", "--archive", "../vendor/geom-2.1.0.bbpkg"], 0)
    manifest = read_text(proj + "/bbpkg.toml")
    contains(manifest, "[dependencies.geom]", true)
    contains(manifest, "version = \"2.1.0\"", true)
    contains(manifest, "archive = \"../vendor/geom-2.1.0.bbpkg\"", true)
    run_cmd(proj, [bbpkg, "verify"], 0)

    # 3. Add HTTPS URL dependency over loopback (single fetch, auto-pinned sha256).
    res_add = run_client(root, fixture_bin, "https:" + root + "/payload.bbpkg",
        ["env", "BBPKG_BIN=" + bbpkg, "sh", "-c",
         "set -eu; port=$(cat port); cd \"" + proj + "\"; " +
         "exec \"$BBPKG_BIN\" add --url \"https://localhost:$port/netmod-0.5.0.bbpkg\" --ca-bundle ../ca.pem"])
    assert_equal(res_add["exit_code"], 0, "add --url: " + string(res_add["stderr"]) + read_text(root + "/peer.stderr"))
    manifest = read_text(proj + "/bbpkg.toml")
    contains(manifest, "[dependencies.netmod]", true)
    contains(manifest, "version = \"0.5.0\"", true)
    contains(manifest, "ca_bundle = \"../ca.pem\"", true)
    run_cmd(proj, [bbpkg, "verify"], 0)

    # Run programs importing all three CLI-added dependencies.
    write_text(proj + "/main.bb",
        "from mathx import scale\nprint(scale(3))\n")
    out = run_cmd(proj, [bluebird, "--module-root", ".bbpkg/modules", "main.bb"], 0)
    assert_equal(string(out["stdout"]), "12\n", "run mathx after add")
    write_text(proj + "/main_geom.bb", "from geom import scale\nprint(scale(3))\n")
    out_g = run_cmd(proj, [bluebird, "--module-root", ".bbpkg/modules", "main_geom.bb"], 0)
    assert_equal(string(out_g["stdout"]), "24\n", "run geom after add --archive")
    write_text(proj + "/main2.bb", "from netmod import scale\nprint(scale(2))\n")
    out2 = run_cmd(proj, [bluebird, "--module-root", ".bbpkg/modules", "main2.bb"], 0)
    assert_equal(string(out2["stdout"]), "22\n", "run netmod after add --url")

    # 4. Remove works completely offline without re-fetching remaining URL dep.
    run_cmd(proj, [bbpkg, "remove", "geom"], 0)
    manifest = read_text(proj + "/bbpkg.toml")
    contains(manifest, "[dependencies.geom]", false)
    contains(manifest, "[dependencies.mathx]", true)
    contains(manifest, "[dependencies.netmod]", true)
    invoke(["test", "!", "-e", proj + "/.bbpkg/modules/geom"], 0)
    run_cmd(proj, [bbpkg, "verify"], 0)
    run_cmd(proj, [bbpkg, "install", "--offline", "--frozen"], 0)

    # Removing a nonexistent dependency fails cleanly.
    missing = run_cmd(proj, [bbpkg, "remove", "geom"], 1)
    contains(string(missing["stderr"]), "not found", true)

fn shared_targets_partial_targets_and_abs_paths(fixture)
    root = temp_path(fixture)
    # 1. Pack and inspect BlueBird's own net package (both targets map to "net.so").
    net_dir = repo + "/build/packages/net"
    net_arc = root + "/net-0.1.0.bbpkg"
    run_cmd(root, [bbpkg, "pack", net_dir, "-o", net_arc], 0)
    info = run_cmd(root, [bbpkg, "inspect", net_arc], 0)
    contains(string(info["stdout"]), "module: net 0.1.0", true)
    contains(string(info["stdout"]), "net/net.so", true)

    # 2. Absolute --path and --archive arguments are automatically relativized in bbpkg.toml.
    proj_path = root + "/proj_path"
    invoke(["mkdir", "-p", proj_path], 0)
    run_cmd(proj_path, [bbpkg, "init", "--name", "uses_net_path"], 0)
    run_cmd(proj_path, [bbpkg, "add", "--path", net_dir], 0)
    m_path = read_text(proj_path + "/bbpkg.toml")
    contains(m_path, "[dependencies.net]", true)
    contains(m_path, "path = \"/", false)
    run_cmd(proj_path, [bbpkg, "verify"], 0)

    proj_arc = root + "/proj_arc"
    invoke(["mkdir", "-p", proj_arc], 0)
    run_cmd(proj_arc, [bbpkg, "init", "--name", "uses_net_arc"], 0)
    run_cmd(proj_arc, [bbpkg, "add", "--archive", net_arc], 0)
    m_arc = read_text(proj_arc + "/bbpkg.toml")
    contains(m_arc, "archive = \"../net-0.1.0.bbpkg\"", true)
    run_cmd(proj_arc, [bbpkg, "verify"], 0)

    write_text(proj_arc + "/main.bb",
        "from net import resolve\nprint(len(resolve(\"127.0.0.1\")) > 0)\n")
    run_cmd(proj_arc, [bluebird, "build", "--module-root", ".bbpkg/modules", "main.bb", "-o", "main.bbc"], 0)
    assert_equal(string(run_cmd(proj_arc, [bluebird, "--module-root", ".bbpkg/modules", "main.bb"], 0)["stdout"]),
        "true\n", "net direct run")
    assert_equal(string(run_cmd(proj_arc, [bbvm, "--module-root", ".bbpkg/modules", "main.bbc"], 0)["stdout"]),
        "true\n", "net bbvm run")

    # 3. Multi-target manifest with separate paths where only the host target .so is built.
    target = trim(string(run_cmd(root, [bluebird, "sdk", "--target"], 0)["stdout"]))
    dual_dir = root + "/vendor/dual"
    invoke(["mkdir", "-p", dual_dir + "/native/" + target], 0)
    write_text(dual_dir + "/bluebird.toml",
        "format = 1\n\n[module]\nname = \"dual\"\nversion = \"1.0.0\"\n" +
        "interface = \"dual.bbi\"\nsource = \"dual.bb\"\n" +
        "\n[native]\nabi = \"0.1\"\nfunctions = [\"double_c\"]\n" +
        "\n[native.targets]\nlinux-x86_64 = \"native/linux-x86_64/dual.so\"\n" +
        "linux-arm64 = \"native/linux-arm64/dual.so\"\n")
    write_text(dual_dir + "/dual.bbi",
        "pub fn double_c(x: int64) -> int64\npub fn report(x: int64) -> string\n")
    write_text(dual_dir + "/dual.bb",
        "pub fn report(x: int64) -> string\n    return f\"dual={double_c(x)}\"\n")
    write_text(dual_dir + "/provider.c",
        "#include \"exports.h\"\n" +
        "static const BBApi *api;\n" +
        "static BBStatus bb_impl_double_c(BBContext *ctx) {\n" +
        "    BBHandle a, r; int64_t v = 0;\n" +
        "    if (api->arg(ctx, 0, &a) || api->as_i64(ctx, a, &v)) return BB_PANIC;\n" +
        "    if (api->integer(ctx, v * 2, &r)) return BB_PANIC;\n" +
        "    return api->result(ctx, r);\n" +
        "}\n" +
        "BBStatus bb_module_init_v1(const BBApi *table, BBModule *module) {\n" +
        "    if (!bb_compatible(table)) return BB_PANIC;\n" +
        "    api = table;\n" +
        "    return bb_register_exports(table, module, NULL, NULL);\n" +
        "}\n")
    gen = run_cmd(root, [bluebird, "sdk", "generate", dual_dir], 0)
    write_text(dual_dir + "/exports.h", string(gen["stdout"]))
    run_cmd(root, ["cc", "-std=c17", "-fPIC", "-shared", "-Wl,-z,defs",
        "-I" + repo + "/include", "-I" + dual_dir, dual_dir + "/provider.c",
        "-o", dual_dir + "/native/" + target + "/dual.so"], 0)
    invoke(["rm", "-f", dual_dir + "/provider.c", dual_dir + "/exports.h"], 0)

    dual_arc = root + "/dual-1.0.0.bbpkg"
    run_cmd(root, [bbpkg, "pack", dual_dir, "-o", dual_arc], 0)
    run_cmd(proj_arc, [bbpkg, "add", "--archive", dual_arc], 0)
    run_cmd(proj_arc, [bbpkg, "verify"], 0)
    write_text(proj_arc + "/dual_main.bb", "from dual import report\nprint(report(9))\n")
    assert_equal(string(run_cmd(proj_arc, [bluebird, "--module-root", ".bbpkg/modules", "dual_main.bb"], 0)["stdout"]),
        "dual=18\n", "partial multi-target run")

    # 4. Native module with zero target .so files present must still be rejected
    # with the module name and checked target paths in the diagnostic.
    invoke(["rm", "-f", dual_dir + "/native/" + target + "/dual.so"], 0)
    no_so = run_cmd(root, [bbpkg, "pack", dual_dir, "-o", root + "/empty_native.bbpkg"], 1)
    contains(string(no_so["stderr"]), "module 'dual' has no built native library", true)
    contains(string(no_so["stderr"]), "native/linux-x86_64/dual.so", true)

    # 5. Absolute --ca-bundle on add --url is relativized cleanly.
    cert = run_cmd(root, ["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2",
        "-subj", "/CN=localhost", "-addext", "subjectAltName=DNS:localhost",
        "-keyout", "key.pem", "-out", "ca.pem"], 0)
    assert_equal(cert["exit_code"], 0, "cert generation")
    proj_tls = root + "/proj_tls_abs"
    invoke(["mkdir", "-p", proj_tls], 0)
    run_cmd(proj_tls, [bbpkg, "init", "--name", "abs_ca"], 0)
    res_tls = run_client(root, fixture_bin, "https:" + net_arc,
        ["env", "BBPKG_BIN=" + bbpkg, "sh", "-c",
         "set -eu; port=$(cat port); cd \"" + proj_tls + "\"; " +
         "exec \"$BBPKG_BIN\" add --url \"https://localhost:$port/net-0.1.0.bbpkg\" --ca-bundle \"" + root + "/ca.pem\""])
    assert_equal(res_tls["exit_code"], 0, "abs ca_bundle: " + string(res_tls["stderr"]) + read_text(root + "/peer.stderr"))
    contains(read_text(proj_tls + "/bbpkg.toml"), "ca_bundle = \"../ca.pem\"", true)
    run_cmd(proj_tls, [bbpkg, "verify"], 0)

run_fixtures_or_fail([
    test_case("CLI usage and init", cli_usage_and_init),
    test_case("pack and inspect determinism", pack_and_inspect_determinism),
    test_case("install verify and runner parity", install_verify_and_run_parity),
    test_case("frozen tamper and update", frozen_tamper_and_update),
    test_case("loopback HTTP and HTTPS fetch", loopback_http_and_https_fetch),
    test_case("add and remove dependencies from CLI", add_and_remove_cli),
    test_case("shared targets partial targets and absolute paths", shared_targets_partial_targets_and_abs_paths)
], "", setup, teardown)
