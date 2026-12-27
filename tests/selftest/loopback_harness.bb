from testenv import run_process

pub fn install_port_helper(root)
    port_helper = "pub fn load_port() -> int32\n    port: int32 = 0\n" +
        "    for digit in bytes(read_text(\"port\")) { port = port * 10 + digit - 48 }\n" +
        "    return port\n"
    write_text(root + "/port_helper.bb", port_helper)

pub fn run_client(root, listener, listener_arg, args)
    supervisor = "set -eu; rm -f port; " +
        "\"$BB_LISTENER\" \"$BB_LISTENER_ARG\" >peer.stdout 2>peer.stderr & peer=$!; " +
        "trap 'kill \"$peer\" 2>/dev/null || :; wait \"$peer\" 2>/dev/null || :' EXIT; " +
        "attempts=0; while ! test -s port; do kill -0 \"$peer\" 2>/dev/null || exit 1; " +
        "attempts=$((attempts + 1)); test \"$attempts\" -lt 1200; sleep 0.01; done; " +
        "\"$@\"; if test \"$BB_LISTENER_ARG\" != reserve; then wait \"$peer\"; fi"
    command = ["env", "BB_LISTENER=" + listener, "BB_LISTENER_ARG=" + listener_arg,
        "sh", "-c", supervisor, "loopback-peer"]
    for arg in args { append(command, arg) }
    return run_process(command, root, 25000, 1048576)
