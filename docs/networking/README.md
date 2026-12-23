# Phase 4.6 · Networking proposal

[Roadmap](../../README.md#phase-4--modules-libraries-and-tooling) · [Extension SDK](../extensions/sdk.md) · [File I/O](../stdlib/io.md)

**Design draft.** The proposed `net` package is BlueBird’s first library outside
the standard library. Its APIs are not installed. Start with Linux x86-64
and ARM64 and keep the package optional. Existing programs must continue
to run without a network library or new native dependencies.

## What works at the Phase 4.5 baseline

The following observations apply to commit `9491def`.

| Area | Evidence | Consequence |
|---|---|---|
| Binary payloads | The [SDK](../../include/bluebird.h) exposes a string view with a byte count and copies a string from a pointer and length. | Embedded NUL and invalid UTF-8 can pass through C without encoding or scanning for a terminator. |
| Byte lists | Each [SDK append](../../src/extensions/runtime.c) creates a local handle and [collection updates](../../src/vm/objects.c) copy storage. | Avoid building a receive buffer one element at a time. |
| Ownership | Local handles expire at return. Persistent handles keep VM values alive, and [file cleanup](../../src/vm/files.c) is private to the VM. | The SDK needs a way to attach cleanup to the last reachable copy of a provider-owned resource. |
| Imports | The [module loader](../../src/compiler/modules.c) accepts a sibling package and special-cases dotted imports for std. Imported modules currently export functions. | Start with explicit imports from `net`. Dotted package paths and exported classes need separate language work. |
| Scheduling | [Callbacks](../extensions/abi.md#synchronous-callbacks) run on the VM owner thread. | A synchronous call pauses that VM. Worker threads must never touch VM handles. |
| Errors | Named throws retain type and message. Typed catches match an exact name. | Use a consistent error type for the first release so one catch covers every networking failure. |

A temporary ABI 0.1 provider on Linux x86-64 used a local Unix stream
socket pair to transfer 16 repetitions of byte values 0 through 255. The
provider took a view, forced collection while the argument was rooted,
transferred the bytes and returned a copied string. The source launcher,
embedded image runner and standalone VM produced identical files under
GC stress. The image required an explicit module root and `--no-native`
rejected loading. This probe covered the extension boundary only. It did
not exercise IP, DNS, TLS or handles escaping a C call.

## 4.6.1 · Resource ownership and socket primitives

### SDK prerequisite

Propose a reusable opaque `resource` value for extensions. Start with a
test provider owning a close counter, before introducing real network I/O.
A provider can adopt a native allocation, borrow a checked resource during
a call and close it explicitly. Each resource records the runtime, provider,
provider-defined kind, open state and cleanup function. The payload is
private to the provider. BlueBird code never receives a pointer or an OS
descriptor.

- Adoption transfers ownership only on success. Clean up the original
  allocation on failure. Reserve a result before accepting a socket where
  possible.
- Copies share identity, including copies in collections and through
  function returns. Retaining the value keeps the resource live. Reject
  foreign kinds and providers before accessing payloads.
- Explicit close invalidates every copy immediately. Repeated close is
  harmless. During nested calls, pin borrowed payloads until the last borrow
  ends. Defer disposal when a callback closes a borrowed resource.
- On collection, panic or runtime shutdown, release each remaining resource
  once. Finalizers cannot call BlueBird, throw or retain values. Run them
  while provider code and state are still available. Review
  [native teardown](../../src/extensions/registry.c) before adding hooks.
- Version the interface, manifest checks, generated registrations, ABI layout
  checks and bytecode descriptors together. Preserve existing 0.1 providers.
  Older runtimes must reject unsupported requirements before initialization.
  Define the exact wire encoding in the SDK change. Never serialize a live resource.

### Package boundary

Use an ordinary mixed C and BlueBird package with a manifest, `.bbi`
interface, BlueBird helpers and per-target shared libraries. C handles
the OS calls. BlueBird handles policy and protocol code. Keep the existing
explicit module root and native opt-out. Compiling, inspecting or verifying
an image must never perform DNS lookups or open sockets.

Proposed call shape for an already connected TCP stream, pending API review.
The example sends one message and reads at most one chunk. A complete
application needs framing and cleanup on error.

```text
from net import connect
from net import send_all
from net import receive
from net import close

peer = connect("127.0.0.1", 9000, 5000)
try
    send_all(peer, "hello\n", 5000)
    print(receive(peer, 4096, 5000))
catch err: NetworkError
    close(peer)
    throw err
close(peer)
```

The first interface should use byte-preserving strings. All sizes and
offsets count bytes. A binary file read currently returns a list of integers.
Plan checked bulk conversions for file interoperability before advertising
a file-to-socket streaming example.

| Proposed function | Contract |
|---|---|
| `resolve(host)` | Return numeric IPv4 and IPv6 address strings in resolver order. Reject empty or NUL-containing hosts. DNS is synchronous and separate from timed socket operations. |
| `connect(address, port, timeout_ms)` | Connect to a numeric address and return a stream. Ports are 1–65535. Close the provisional descriptor on every failure. |
| `listen(address, port, backlog)` | Bind an explicit numeric address and return a listener. Permit port zero for OS assignment. Require a positive backlog. |
| `local_port(socket)` | Return the actual local port, including after a port-zero bind. |
| `accept(listener, timeout_ms)` | Return an independently owned stream. Closing the listener leaves accepted streams usable. |
| `send(stream, data, timeout_ms)` | Return the number of bytes sent, possibly fewer than supplied. Empty input returns zero. Avoid process termination on a broken pipe. |
| `receive(stream, limit, timeout_ms)` | Require 1–1048576 bytes. Return up to that many bytes. An empty result denotes orderly peer shutdown. A timeout throws. |
| `close(socket)` | Invalidate the shared resource. Return no value. Repeated calls succeed. |

Use synchronous calls backed by nonblocking descriptors and readiness
waiting. Each timed operation gets one monotonic deadline. Zero means an
immediate attempt and negative values are invalid. Retry interruptions
and transient readiness changes within the original budget. Set close-on-exec
on every created and accepted descriptor. Suppress broken-pipe signals per
send without altering the embedding application's process-wide signal policy.

Raise `NetworkError` for socket failures, invalid operations and timeouts.
Include the operation and reason in the message. Treat messages as human
diagnostics. Never encode a timeout as EOF. A failed connect or accept must
not publish a partial handle.

## 4.6.2 · TCP helpers and UDP

- Add `send_all` with one deadline across all partial sends. On failure,
  report progress and never silently replay bytes. Use a native helper if
  the language lacks efficient byte slicing or monotonic time.
- Define length-bounded framing helpers and half-close semantics. TCP
  reads do not imply message boundaries.
- Add datagram send and receive with explicit peer address and port.
  Preserve packet boundaries, distinguish truncation and accept empty
  datagrams. Keep stream EOF rules out of the datagram API.

## 4.6.3 · HTTP/1.1

Build request and response parsing in BlueBird. Test it independently with
fragmented input before adding client and server adapters. Specify bounds
for headers and bodies, framing rules, chunked transfer, connection reuse
and cleanup. Reject ambiguous framing. Keep the first client explicit
about plain HTTP and do not silently downgrade HTTPS.

## 4.6.4 · TLS and concurrency

Choose an established TLS implementation in a separate review. Define
certificate and hostname verification, trust configuration and local test
certificates. Decide how cancellation, backpressure and concurrent clients
interact with the VM owner thread before adding asynchronous APIs.

## Acceptance sequence

Write the failing tests for each stage before implementing that stage.

1. **SDK lifetime.** Exercise aliases, GC stress, persistent roots, reentrant
   close, wrong-provider access, initialization failure, throw, panic and
   shutdown. Assert exact cleanup counts, including before library unload.
   Run existing ABI 0.1 fixtures unchanged.
2. **Local transport.** Exercise binary round trips, partial transfers,
   interrupted waits, peer shutdown, repeated close and descriptor reuse.
   Use a socket pair or loopback with an ephemeral port, a synchronized
   peer and an external timeout. Never depend on public internet access.
3. **IP and resolution.** Test loopback on IPv4 and IPv6 where available,
   refusal, bind conflicts, port validation and cleanup under descriptor
   pressure. Inject deterministic resolver answers for success and failure.
4. **Distribution.** Test source and both image runners, the native opt-out,
   missing providers, incompatible ABI versions and relocation. Verify on
   x86-64 and ARM64 with sanitizer coverage on the desktop.
5. **User documentation.** Publish runnable package examples and check
   their exact output in CI before marking a stage complete.
