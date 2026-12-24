from std.string import split
from std.string import trim
from http import parse_response
from net import connect_host
from net import send_all
from net import receive
from net import close

fn authority(host, port)
    if len(host) == 0 or len(host) > 253 or port < 1 or port > 65535
        throw HTTPError("invalid HTTP authority")
    ipv6 = false
    for octet in bytes(host)
        if octet == 58 { ipv6 = true }
        if octet != 58 and not ((octet >= 48 and octet <= 57) or (octet >= 65 and octet <= 90) or (octet >= 97 and octet <= 122) or octet == 45 or octet == 46)
            throw HTTPError("invalid HTTP host")
    result = host
    if ipv6 { result = "[" + host + "]" }
    if port != 80 { result = result + ":" + string(port) }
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

fn request_head(method, host, port, target, body, close_after)
    if method != "GET" and method != "HEAD" and method != "POST"
        throw HTTPError("unsupported HTTP method")
    if len(target) == 0 or len(method) + len(target) + 10 > 8192 or target[0] != "/"
        throw HTTPError("expected an origin-form HTTP target")
    validate_target(bytes(target))
    if len(body) > 1048576 { throw HTTPError("HTTP request body too large") }
    head = method + " " + target + " HTTP/1.1\r\nHost: " + authority(host, port) + "\r\n"
    if close_after { head = head + "Connection: close\r\n" }
    return bytes(head + "Content-Length: " + string(len(body)) + "\r\n\r\n")

fn tail(data, start)
    rest = []
    for i in start..len(data)
        append(rest, data[i])
    return bytes(rest)

fn lower_ascii(text)
    result = []
    for octet in bytes(text)
        if octet >= 65 and octet <= 90 { octet = octet + 32 }
        append(result, octet)
    return string(bytes(result))

fn peer_closes(reply)
    for pair in reply["headers"]
        if pair[0] == "connection"
            for option in split(pair[1], ",")
                if lower_ascii(trim(option)) == "close" { return true }
    return false

fn read_reply(stream, method, timeout_ms, session)
    data = bytes([])
    eof = false
    interim = 0
    while true
        reply = parse_response(data, method, eof)
        if reply["complete"]
            status = reply["status"]
            if status == 101 { throw HTTPError("HTTP upgrade is unsupported") }
            if status >= 200
                if session
                    if reply["consumed"] != len(data)
                        throw HTTPError("unexpected bytes after HTTP response")
                    reply["reusable"] = not eof and not peer_closes(reply)
                return reply
            interim = interim + 1
            if interim > 16 { throw HTTPError("too many informational responses") }
            data = tail(data, reply["consumed"])
        else
            chunk = receive(stream, 16384, timeout_ms)
            eof = len(chunk) == 0
            if len(data) + len(chunk) > 2097152
                throw HTTPError("HTTP response wire buffer too large")
            data = data + chunk

pub fn request(method: string, host: string, port: int32, target: string, body: bytes, timeout_ms: int32) -> dict
    head = request_head(method, host, port, target, body, true)
    stream = connect_host(host, port, timeout_ms)
    reply = {}
    try
        send_all(stream, head + body, timeout_ms)
        reply = read_reply(stream, method, timeout_ms, false)
    catch e: Error
        close(stream)
        throw e
    close(stream)
    return reply


pub fn open_session(host: string, port: int32, timeout_ms: int32) -> dict
    authority(host, port)
    stream = connect_host(host, port, timeout_ms)
    return {"stream": stream, "host": host, "port": port}

pub fn request_next(session: dict, method: string, target: string, body: bytes, timeout_ms: int32) -> dict
    head = request_head(method, session["host"], session["port"], target, body, false)
    stream: resource = session["stream"]
    reply = {}
    try
        send_all(stream, head + body, timeout_ms)
        reply = read_reply(stream, method, timeout_ms, true)
    catch e: Error
        close(stream)
        throw e
    if not reply["reusable"] { close(stream) }
    return reply

pub fn close_session(session: dict) -> none
    close(session["stream"])
