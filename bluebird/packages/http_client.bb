from http import scan_head
from http import body_progress
from std.string import byte_slice
from http import connection_closes
from http import parse_response
from http import parse_response_head
from http import parse_chunk_head
from http import parse_trailer_section
from net import connect_host
from net import tls_connect
from net import send_all
from net import receive
from net import close

fn authority(host, port, default_port)
    if len(host) == 0 or len(host) > 253 or port < 1 or port > 65535
        throw HTTPError("invalid HTTP authority")
    ipv6 = false
    for octet in bytes(host)
        if octet == 58 { ipv6 = true }
        if octet != 58 and not ((octet >= 48 and octet <= 57) or (octet >= 65 and octet <= 90) or (octet >= 97 and octet <= 122) or octet == 45 or octet == 46)
            throw HTTPError("invalid HTTP host")
    result = host
    if ipv6 { result = "[" + host + "]" }
    if port != default_port { result = result + ":" + string(port) }
    return result

fn hex_digit(octet)
    return (octet >= 48 and octet <= 57) or (octet >= 65 and octet <= 70) or (octet >= 97 and octet <= 102)

fn validate_target(data)
    delimiters = bytes("!-._~$&'()*+,;=:@/?")
    i = 0
    while i < len(data)
        octet = data[i]
        if octet == 37
            if i + 2 >= len(data) or not hex_digit(data[i + 1]) or not hex_digit(data[i + 2])
                throw HTTPError("invalid HTTP percent escape")
            i = i + 3
        else
            allowed = (octet >= 48 and octet <= 57) or (octet >= 65 and octet <= 90) or (octet >= 97 and octet <= 122)
            if not allowed
                for delimiter in delimiters
                    if octet == delimiter { allowed = true }
            if not allowed { throw HTTPError("invalid HTTP target") }
            i = i + 1

fn compose_head(method, host, port, target, length, close_after, default_port, extra)
    if len(target) == 0 or len(method) + len(target) + 10 > 8192 or target[0] != "/"
        throw HTTPError("expected an origin-form HTTP target")
    validate_target(bytes(target))
    if length < 0 or length > 1048576 { throw HTTPError("HTTP request body too large") }
    head = method + " " + target + " HTTP/1.1\r\nHost: " + authority(host, port, default_port) + "\r\n"
    if close_after { head = head + "Connection: close\r\n" }
    return bytes(head + extra + "Content-Length: " + string(length) + "\r\n\r\n")

fn request_head(method, host, port, target, length, close_after, default_port)
    if method != "GET" and method != "HEAD" and method != "POST"
        throw HTTPError("unsupported HTTP method")
    return compose_head(method, host, port, target, length, close_after, default_port, "")

fn time_left(deadline, clock)
    left = deadline - clock()
    if left <= 0 { throw NetworkError("HTTP request deadline elapsed") }
    return int32(left)

fn read_reply(stream, method, timeout_ms, session, deadline, clock)
    wire = []
    cursor = 0
    head = {}
    state = []
    eof = false
    interim = 0
    while true
        if len(head) == 0
            end = scan_head(wire, cursor, eof)
            cursor = len(wire)
            if end >= 0 { head = parse_response_head(bytes(wire), method, eof) }
        done = false
        if len(head) > 0
            next = body_progress(wire, head, state, eof)
            state = next[1]
            done = next[0]
        if done
            data = bytes(wire)
            reply = parse_response(data, method, eof)
            status = reply["status"]
            if status == 101 { throw HTTPError("HTTP upgrade is unsupported") }
            if status >= 200
                if session
                    if reply["consumed"] != len(data)
                        throw HTTPError("unexpected bytes after HTTP response")
                    reply["reusable"] = not eof and not connection_closes(reply)
                return reply
            interim = interim + 1
            if interim > 16 { throw HTTPError("too many informational responses") }
            wire = list(byte_slice(data, reply["consumed"], len(data)))
            cursor = 0
            head = {}
            state = []
        else
            if deadline > 0 { timeout_ms = time_left(deadline, clock) }
            chunk = receive(stream, 16384, timeout_ms)
            eof = len(chunk) == 0
            if len(wire) + len(chunk) > 2097152
                throw HTTPError("HTTP response wire buffer too large")
            for c in chunk { append(wire, c) }

fn single_request(stream, method, wire, timeout_ms)
    reply = {}
    try
        send_all(stream, wire, timeout_ms)
        reply = read_reply(stream, method, timeout_ms, false, 0, 0)
    catch e: Error
        close(stream)
        throw e
    close(stream)
    return reply

pub fn request(method: string, host: string, port: int32, target: string, body: bytes, timeout_ms: int32) -> dict
    wire = request_head(method, host, port, target, len(body), true, 80) + body
    stream = connect_host(host, port, timeout_ms)
    return single_request(stream, method, wire, timeout_ms)

pub fn open_session(host: string, port: int32, timeout_ms: int32) -> dict
    authority(host, port, 80)
    stream = connect_host(host, port, timeout_ms)
    return {"stream": stream, "host": host, "port": port}

pub fn request_next(session: dict, method: string, target: string, body: bytes, timeout_ms: int32) -> dict
    head = request_head(method, session["host"], session["port"], target, len(body), false, 80)
    stream: resource = session["stream"]
    reply = {}
    try
        send_all(stream, head + body, timeout_ms)
        reply = read_reply(stream, method, timeout_ms, true, 0, 0)
    catch e: Error
        if e.message == "socket is closed" { throw HTTPError("session closed") }
        close(stream)
        throw e
    if not reply["reusable"] { close(stream) }
    return reply

pub fn close_session(session: dict) -> none
    close(session["stream"])


fn stream_upload(stream, length, produce, timeout_ms)
    sent = 0
    while sent < length
        limit = length - sent
        if limit > 16384 { limit = 16384 }
        chunk: bytes = produce(sent, limit)
        if len(chunk) == 0 or len(chunk) > limit
            throw HTTPError("upload producer returned an invalid chunk length")
        send_all(stream, chunk, timeout_ms)
        sent = sent + len(chunk)

fn stream_more(stream, timeout_ms)
    data = receive(stream, 16384, timeout_ms)
    if len(data) == 0 { throw HTTPError("truncated chunked response") }
    return data

fn stream_chunked(stream, data, consume, timeout_ms, head)
    received = 0
    chunks = 0
    while true
        header = parse_chunk_head(data, false)
        while not header["complete"]
            data = data + stream_more(stream, timeout_ms)
            header = parse_chunk_head(data, false)
        left = header["size"]
        data = byte_slice(data, header["consumed"], len(data))
        if left == 0 { break }
        chunks = chunks + 1
        if chunks > 4096 { throw HTTPError("too many chunks") }
        if received + left > 1048576 { throw HTTPError("body too large") }
        received = received + left
        while left > 0
            if len(data) == 0 { data = stream_more(stream, timeout_ms) }
            if len(data) <= left
                consume(data)
                left = left - len(data)
                data = bytes([])
            else
                octets = []
                for i in 0..left
                    append(octets, data[i])
                consume(bytes(octets))
                data = byte_slice(data, left, len(data))
                left = 0
        while len(data) < 2
            data = data + stream_more(stream, timeout_ms)
        if data[0] != 13 or data[1] != 10 { throw HTTPError("invalid chunk terminator") }
        data = byte_slice(data, 2, len(data))
    trailer = parse_trailer_section(data, false)
    while not trailer["complete"]
        data = data + stream_more(stream, timeout_ms)
        trailer = parse_trailer_section(data, false)
    if trailer["consumed"] != len(data) { throw HTTPError("unexpected bytes after HTTP response") }
    head["trailers"] = trailer["trailers"]
    head["received"] = received
    return head

fn stream_download(stream, method, consume, timeout_ms)
    data = bytes([])
    head = {}
    interim = 0
    eof = false
    while true
        head = parse_response_head(data, method, eof)
        if head["complete"]
            if head["status"] == 101 { throw HTTPError("HTTP upgrade is unsupported") }
            data = byte_slice(data, head["consumed"], len(data))
            if head["status"] >= 200 { break }
            interim = interim + 1
            if interim > 16 { throw HTTPError("too many informational responses") }
        else
            chunk = receive(stream, 16384, timeout_ms)
            eof = len(chunk) == 0
            data = data + chunk
    if head["chunked"]
        return stream_chunked(stream, data, consume, timeout_ms, head)
    length = head["length"]
    received = 0
    while true
        received = received + len(data)
        if received > 1048576 or (length >= 0 and received > length)
            throw HTTPError("HTTP response exceeds its body limit")
        if len(data) > 0 { consume(data) }
        if received == length { break }
        limit = 16384
        if length >= 0 and length - received < limit { limit = length - received }
        data = receive(stream, limit, timeout_ms)
        if len(data) == 0
            if length >= 0 { throw HTTPError("truncated message") }
            break
    head["received"] = received
    return head

pub fn request_stream(method: string, host: string, port: int32, target: string, length: int32, produce: callable, consume: callable, timeout_ms: int32) -> dict
    head = request_head(method, host, port, target, length, true, 80)
    stream = connect_host(host, port, timeout_ms)
    reply = {}
    try
        send_all(stream, head, timeout_ms)
        stream_upload(stream, length, produce, timeout_ms)
        reply = stream_download(stream, method, consume, timeout_ms)
    catch e: Error
        close(stream)
        throw e
    close(stream)
    return reply


pub fn request_tls(method: string, host: string, port: int32, target: string, body: bytes, ca_file: string, timeout_ms: int32) -> dict
    wire = request_head(method, host, port, target, len(body), true, 443) + body
    stream = tls_connect(host, port, ca_file, timeout_ms)
    return single_request(stream, method, wire, timeout_ms)

fn header_line(name: string, value: string)
    if len(name) == 0 or len(name) + len(value) > 8190
        throw HTTPError("invalid header length")
    for c in bytes(name)
        if not ((c >= 65 and c <= 90) or (c >= 97 and c <= 122) or (c >= 48 and c <= 57) or c == 45)
            throw HTTPError("invalid header name")
    for c in bytes(value)
        if c < 32 or c > 126 { throw HTTPError("invalid header value") }
    return name + ": " + value + "\r\n"

fn extra_headers(headers)
    if len(headers) > 97 { throw HTTPError("too many headers") }
    reserved = ["host","connection","content-length","transfer-encoding","upgrade","expect","te","trailer","proxy-connection","keep-alive"]
    seen = []
    extra = ""
    for name, value in headers
        line = header_line(name, value)
        key = lower(name)
        if contains(reserved,key) or contains(seen,key) { throw HTTPError("reserved or duplicate header") }
        append(seen,key)
        extra = extra + line
        if len(extra) > 32000 { throw HTTPError("header section too large") }
    return extra

# The options module supplies a monotonic clock without making existing
# clients depend on a second native package.
pub fn timed_exchange(method: string, host: string, port: int32, target: string, body: bytes, headers: dict, deadline: int64, clock: callable, secure: bool, ca_file: string) -> dict
    if not contains(["GET","HEAD","POST","PUT","PATCH","DELETE","OPTIONS"],method)
        throw HTTPError("unsupported HTTP method")
    standard = 80
    if secure { standard = 443 }
    wire = compose_head(method,host,port,target,len(body),true,standard,extra_headers(headers)) + body
    stream = 0
    if secure
        stream = tls_connect(host,port,ca_file,time_left(deadline,clock))
    else
        stream = connect_host(host,port,time_left(deadline,clock))
    result = {}
    try
        send_all(stream,wire,time_left(deadline,clock))
        result = read_reply(stream,method,0,false,deadline,clock)
        time_left(deadline,clock)
    catch e: Error
        close(stream)
        throw e
    close(stream)
    return result
