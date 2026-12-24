# TCP sockets

The optional `net` package supports synchronous TCP streams and listeners on
Linux x86-64 and ARM64. Run `make net`, then copy `build/packages/net` beside
your BlueBird source file. Import the functions you need from `net`. For a
compiled `.bbc` file, pass the directory containing the `net` package as
`--module-root` to either `bluebird` or `bbvm`. Native loading follows the
existing `--no-native` policy.

| Function | Behavior |
|---|---|
| `listen(address, port, backlog)` | Bind a numeric IPv4 or IPv6 address. Use port zero for an OS-assigned port and a positive backlog. |
| `local_port(socket)` | Return the local port of a listener or connected stream. |
| `connect(address, port, timeout_ms)` | Open a TCP stream to a numeric address and a port from 1 through 65535. |
| `accept(listener, timeout_ms)` | Return a stream that stays usable after the listener closes. |
| `send(stream, data, timeout_ms)` | Send packed `bytes` and return the count written. Callers must handle short writes. An empty payload returns zero. |
| `receive(stream, limit, timeout_ms)` | Read up to `limit` bytes, with a limit from 1 through 1 MiB. Empty bytes indicate orderly peer shutdown. |
| `close(socket)` | Close the socket for all its aliases. Repeated calls succeed. |

TCP is a byte stream. A send can take multiple receives, and a receive can
contain bytes from several sends. Protocol code is responsible for framing.
Timed calls use a monotonic deadline. A timeout of zero tries immediately.
Timeouts, closed sockets, and OS errors raise `NetworkError`. Releasing an
unreachable socket also closes its descriptor.

Use `127.0.0.1` or `::1` for a loopback listener. Use normal OS permissions
and network policy when choosing an address to bind or connect to.

The [integration tests](../../tests/bytecode/network.py) include a loopback
example with an ephemeral port and binary data. Hostname resolution,
HTTP, TLS, and asynchronous I/O are later milestones.
