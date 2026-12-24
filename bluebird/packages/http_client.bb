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

fn request_head(method, host, port, target, body)
    if method != "GET" and method != "HEAD" and method != "POST"
        throw HTTPError("unsupported HTTP method")
    if len(target) == 0 or len(target) > 8192 or target[0] != "/"
        throw HTTPError("expected an origin-form HTTP target")
    for octet in bytes(target)
        if octet <= 32 or octet >= 127 or octet == 35
            throw HTTPError("invalid HTTP target")
    if len(body) > 1048576 { throw HTTPError("HTTP request body too large") }
    return bytes(method + " " + target + " HTTP/1.1\r\nHost: " + authority(host, port) + "\r\nConnection: close\r\nContent-Length: " + string(len(body)) + "\r\n\r\n")

fn tail(data, start)
    rest = []
    for i in start..len(data)
        append(rest, data[i])
    return bytes(rest)

fn read_reply(stream, method, timeout_ms)
    data = bytes([])
    eof = false
    interim = 0
    while true
        reply = parse_response(data, method, eof)
        if reply["complete"]
            status = reply["status"]
            if status == 101 { throw HTTPError("HTTP upgrade is unsupported") }
            if status >= 200 { return reply }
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
    head = request_head(method, host, port, target, body)
    stream = connect_host(host, port, timeout_ms)
    reply = {}
    try
        send_all(stream, head + body, timeout_ms)
        reply = read_reply(stream, method, timeout_ms)
    catch e: Error
        close(stream)
        throw e
    close(stream)
    return reply
