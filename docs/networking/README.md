# TCP sockets

The optional `net` package supports synchronous TCP streams and listeners on
Linux x86-64 and ARM64. Install pkg-config and the OpenSSL development headers and libraries. Run `make net`, then copy `build/packages/net` beside
your BlueBird source file. Import the functions you need from `net`. For a
compiled `.bbc` file, pass the directory containing the `net` package as
`--module-root` to either `bluebird` or `bbvm`. Native loading follows the
existing `--no-native` policy.

| Function | Behavior |
|---|---|
| `listen(address, port, backlog)` | Bind a numeric IPv4 or IPv6 address, including scoped IPv6 addresses. Use port zero for an OS-assigned port and a positive backlog. |
| `local_port(socket)` | Return the local port of a listener or connected stream. |
| `connect(address, port, timeout_ms)` | Open a TCP stream to a numeric address and a port from 1 through 65535. |
| `accept(listener, timeout_ms)` | Return a stream that stays usable after the listener closes. |
| `send(stream, data, timeout_ms)` | Send packed `bytes` and return the count written. Callers must handle short writes. An empty payload returns zero. |
| `receive(stream, limit, timeout_ms)` | Read up to `limit` bytes, with a limit from 1 through 1 MiB. Empty bytes indicate orderly peer shutdown. |
| `resolve(host)` | Return numeric addresses in the system resolver's order. |
| `connect_host(host, port, timeout_ms)` | Resolve a name and try the returned addresses in order. Socket attempts share one timeout. |
| `send_all(stream, data, timeout_ms)` | Send the whole packed buffer and return its length. The timeout applies across all partial writes. |
| `receive_exact(stream, size, timeout_ms)` | Return exactly `size` bytes, from zero through 1 MiB. EOF before that size raises `NetworkError`. |
| `shutdown_write(stream)` | End the write side once while keeping reads available. All aliases share this state. |
| `close(socket)` | Close the socket for all its aliases. Repeated calls succeed. |

TCP is a byte stream. A send can take multiple receives, and a receive can
contain bytes from several sends. Protocol code is responsible for framing.
Timed calls use a monotonic deadline. A timeout of zero tries immediately.
Timeouts, closed sockets, and OS errors raise `NetworkError`. Releasing an
unreachable socket also closes its descriptor.

Resolution uses the operating system's synchronous resolver, including its
hosts file and DNS configuration. Numeric addresses returned by `resolve` can be passed to `connect` and
`listen`, including IPv6 addresses with a scope. The socket timeout in `connect_host`
starts after resolution. A failing `send_all` or `receive_exact` reports the
number of bytes transferred in its error message. A partial transfer has
already changed the stream. In particular, a failed exact read consumes any
bytes already read, and callers should avoid replaying a partial send.

Use `127.0.0.1` or `::1` for a loopback listener. Use normal OS permissions
and network policy when choosing an address to bind or connect to.

The [integration tests](../../tests/selftest/test_network.bb) include a loopback
example with an ephemeral port and binary data. See the HTTP and TLS sections below for higher-level interfaces.

## HTTP/1.1 parser

Install pkg-config and the OpenSSL development headers and libraries. Run `make net` and copy `build/packages/http.bb` next to your source and import
`parse_request` or `parse_response` from `http`. The parser is written in
BlueBird and can run with `--no-native`.

- `parse_request(data: bytes, eof: bool)` parses a request.
- `parse_request_head(data: bytes, eof: bool)` validates the request line and
  headers, including framing, and reports their boundary without waiting for
  the body.
- `parse_response(data: bytes, request_method: string, eof: bool)` parses
  a response. Pass the original request method so HEAD and successful
  CONNECT responses leave subsequent bytes untouched.

Pass the accumulated receive buffer. Set `eof` only after the input ends.
Incomplete input returns `{"complete": false, "consumed": 0}`. Retry with
the same prefix and more data. Invalid framing or EOF before a required
delimiter or body byte throws `HTTPError`.

A complete result contains `complete`, `consumed`, `headers`, `trailers`,
and a packed `body`. Requests also include `method` and `target`. Responses
include integer `status` and `reason`. Header names are lowercase and the
list of name/value pairs preserves order and repeated fields. Use
`consumed` to find the next message or the start of tunnel data.

HEAD and 304 response lengths are validated as metadata and do not count
toward the body limit. Successful CONNECT responses end at the header
boundary and ignore framing headers.

This first parser supports CRLF, fixed-length and chunked bodies, and
close-delimited responses. It rejects duplicate Content-Length, combined
Transfer-Encoding and Content-Length, and transfer codings other than
chunked. Well-formed chunk extensions are ignored within the 128-byte
chunk-line limit. Other limits are 8 KiB per start
or header line, 32 KiB and 100 fields per header or trailer section, 4,096
chunks, and 1 MiB of decoded body data. Targets and authority are returned
for caller validation. Socket adapters and HTTP client/server APIs are
separate stages.

[Parser examples and conformance cases](../../tests/http/cases.bb)

## HTTP/1.1 client

Install pkg-config and the OpenSSL development headers and libraries. Run `make net`, then copy `http_client.bb`, `http.bb`, and the `net`
directory from `build/packages` beside your source.

```text
from http_client import request

reply = request("GET", "127.0.0.1", 8080, "/", bytes([]), 1000)
print(reply["status"], string(reply["body"]))
```

`request(method, host, port, target, body, timeout_ms)` supports GET, HEAD,
and POST with an origin-form target such as `/items?q=blue`. The target must
already be URL-encoded as needed. The client rejects malformed percent
escapes and characters outside the origin-form path and query grammar. Supply an unbracketed hostname or IP
literal and a packed bytes body. The result has the same fields as
`parse_response`.

Each call opens one plain HTTP connection, sends `Host`, `Connection: close`,
and `Content-Length`, and closes the socket on completion or a catchable
error. It skips up to 16 informational responses and rejects upgrades.
The timeout applies separately to connecting, sending, and each individual
receive. DNS resolution and the total duration of the request are outside
that budget. Request and decoded response bodies have a 1 MiB limit, and
the response wire buffer is limited to 2 MiB.

This API uses explicit plain-HTTP endpoints. The TLS section below documents HTTPS. For custom headers and redirects, install `http_options` alongside `http_client` and `http_clock`.

```bluebird
from http_options import request_options
reply = request_options("GET", "localhost", 8080, "/start", bytes(""), {"X-Mode": "test"}, 2000, 2)
```

`request_tls_options` takes an additional `ca_file` immediately after the headers.
Both accept GET, HEAD, POST, PUT, PATCH, DELETE and OPTIONS. Header names use
ASCII letters, digits and hyphens. Values use printable ASCII. The client rejects
case-insensitive duplicates and reserves host, framing and connection controls.
A positive timeout in milliseconds covers all exchanges. Blocking system calls
such as name resolution may return after the deadline.
Zero redirects returns the first response. Limits 1 through 8 allow a bodyless
GET or HEAD to follow 301, 302, 303, 307 and 308 responses with one Location
starting with a single slash. The host, port and transport stay fixed. Missing
Location returns the response. Invalid locations and exhausted limits raise `HTTPError`.

For sequential requests to one origin, use
`open_session(host, port, timeout_ms)`, then call
`request_next(session, method, target, body, timeout_ms)`.
The response adds a `reusable` flag. A close-delimited response or
`Connection: close` retires the socket. A transfer or parser error also
closes it and propagates to the caller. Call `close_session(session)`
when done. The session performs one request at a time and never retries
a failed request automatically. A request on a retired session raises
`HTTPError("session closed")`. Open a new session before sending the next request.

### Streaming client bodies

Use `request_stream(method, host, port, target, length, produce, consume,
timeout_ms)` for one request with a known upload length. The producer
receives `(offset, limit)` and returns a nonempty packed chunk no larger than
the requested limit. It runs only when there are upload bytes remaining.

The consumer receives nonempty packed chunks up to 16 KiB. The result
contains response metadata and `received`, the number of body bytes
delivered to the consumer. Uploads and downloads retain the 1 MiB message
limit. The streaming path accepts fixed-length, close-delimited, and chunked
responses. For chunked responses it delivers decoded bytes to the consumer
and returns validated trailers in the response metadata.

Callbacks run synchronously. A callback or transfer error closes the socket
and propagates. A consumer can receive partial data before a subsequent
timeout or premature EOF. Socket timeouts still apply per operation.

## HTTP/1.1 server adapter

Install pkg-config and the OpenSSL development headers and libraries. Run `make net`, then copy `http_server.bb`, `http.bb`, and the `net`
directory from `build/packages` beside your source. Pass a listener and a named
function to `serve_once`.

```text
from net import listen
from net import close
from http_server import serve_once

fn hello(req)
    return {"status": 200, "body": bytes("hello\n")}

listener = listen("127.0.0.1", 8080, 4)
serve_once(listener, hello, 1000)
close(listener)
```

The adapter accepts one connection, passes the parsed request dictionary to
the handler, writes a fixed-length response, and closes that connection.
The caller retains the listener and can call `serve_once` again. The handler
returns a dictionary with an integer final status (200 through 599) and a
packed bytes body. HEAD responses send the representation length and omit
the body. Use an empty body for 204, 205, and 304.

Malformed requests receive an empty 400 response. CONNECT receives an empty
501 response. Requests with `Expect` receive an empty 417 response once the
headers are complete so clients waiting for `100 Continue` can stop. Network errors and catchable handler errors propagate to the
caller after the accepted socket closes. The timeout applies separately
to accept, each receive, and the final send. The wire buffer cap is 2 MiB,
and request and response bodies are capped at 1 MiB.

For bounded HTTP/1.1 connection reuse, call
`serve_session(listener, handler, timeout_ms, max_requests)`. It accepts
one connection and handles up to 1,024 requests in arrival order. It uses
the requested limit, preserves pipelined bytes between requests, and closes
after the final response, a request with `Connection: close`, EOF, or an
error. Each response is framed independently. A positive timeout sets one
monotonic read deadline per request, shared by headers and body, including
streaming reads. Each keep-alive request starts a fresh budget. Zero polls
without waiting. Deploy the `http_clock` package installed by `make net`
alongside `net` for the server. Sends retain per-operation timeouts.

Custom response headers, upgrades, and sending `100 Continue` remain
outside the adapter's scope.

### Streaming server bodies

`serve_stream(listener, consume, handler, produce, timeout_ms)` accepts
one request. It calls `consume(head, chunk)` for each nonempty piece of the
fixed-length upload, then calls `handler(head)` to get a dictionary with
integer `status` and response `length`. To send the response it calls
`produce(head, offset, limit)` until that length has been sent. Each
callback chunk is bounded by 16 KiB, and each body is limited to 1 MiB.
HEAD replies do not call the producer.

The streaming adapter closes the accepted socket on completion or a
catchable error. It rejects chunked uploads with 501 before reading a body.
The buffered server adapter still accepts chunked uploads.

## UDP datagrams

The optional `net` package also provides numeric IPv4 and IPv6 UDP sockets.

| Function | Behavior |
|---|---|
| `udp_bind(address, port)` | Bind a datagram socket. Port zero requests an OS-assigned port. Use `local_port` to look it up. |
| `send_to(socket, address, port, data, timeout_ms)` | Send a single packed bytes datagram to the given peer. Empty bytes send a real empty datagram. |
| `receive_from(socket, limit, timeout_ms)` | Receive one datagram, with a buffer limit from 1 through 65,535 bytes. Return `data`, numeric `address`, integer `port`, and boolean `truncated`. |
| `close(socket)` | Close the datagram socket for all aliases. |

If a datagram is larger than the receive buffer, the result contains its
prefix and sets `truncated` to true. The rest of that packet is discarded.
An empty datagram is a successful receive. A timeout raises `NetworkError`.

```text
from net import udp_bind
from net import local_port
from net import send_to
from net import receive_from
from net import close

receiver = udp_bind("127.0.0.1", 0)
sender = udp_bind("127.0.0.1", 0)
send_to(sender, "127.0.0.1", local_port(receiver), bytes("hello"), 1000)
print(string(receive_from(receiver, 64, 1000)["data"]))
close(sender)
close(receiver)
```


## TLS and HTTPS

The `net` provider uses OpenSSL 3.x. Building it requires the OpenSSL
development headers and libraries. Install `pkg-config` or set
`OPENSSL_CFLAGS` and `OPENSSL_LIBS` when building `make net`. Running the TLS
loopback tests also requires the `openssl` command and OpenSSL development libraries.

`tls_connect(host, port, ca_file, timeout_ms)` opens a verified TLS stream.
It requires TLS 1.2 or later and matches a DNS or IP subject alternative
name. DNS names are sent as SNI. An empty `ca_file` uses OpenSSL's system
trust paths. An explicit PEM file supplies the trust anchors for that
connection. Verification cannot be disabled. The connect deadline covers
TCP connection attempts and the TLS handshake after synchronous resolution.

Use `send`, `send_all`, `receive`, and `receive_exact` with the resulting
resource. TLS EOF requires a peer close notification. An abrupt transport
close is an error. Close releases the shared resource and attempts a
nonblocking TLS close notification. TCP write-side half-close does not apply
to TLS streams.

`request_tls(method, host, port, target, body, ca_file, timeout_ms)` performs
one HTTPS request and returns the buffered HTTP response. It always uses
TLS and does not retry over plain HTTP. Server-side TLS termination and
HTTPS connection reuse are separate extensions.

## Resuming a partial read

Install `build/packages/net_progress.bb`, `net` and `http_clock` together.
Use `from net_progress import receive_progress` for resumable stream reads.
The original `receive_exact` contract is unchanged.

`receive_progress(stream, size, timeout_ms)` accepts 0 through 1 MiB.
It uses a single monotonic deadline. Its dictionary contains the bytes
actually consumed in `data`, a boolean `complete`, a `status` of `complete`,
`timeout`, `eof` or `error`, and a `message` for errors and timeouts.
Invalid arguments or an unusable stream can throw before the read starts.
After a timeout, keep the returned bytes and request only the remaining
count. No consumed bytes are replayed by the next read.
