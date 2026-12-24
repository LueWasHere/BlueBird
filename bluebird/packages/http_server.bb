from std.string import split
from std.string import trim
from http import parse_request
from http import parse_request_head
from net import accept
from net import receive
from net import send_all
from net import close

fn read_request(stream, data, timeout_ms)
    eof = false
    head_checked = false
    while true
        if not head_checked
            head = parse_request_head(data, eof)
            if head["complete"]
                for field in head["headers"]
                    if field[0] == "expect" { return [417, {}, data] }
                if head["method"] == "CONNECT" { return [501, {}, data] }
                head_checked = true
        if head_checked
            parsed = parse_request(data, eof)
            if parsed["complete"] { return [0, parsed, data] }
        chunk = receive(stream, 16384, timeout_ms)
        eof = len(chunk) == 0
        if eof and len(data) == 0 { return [-1, {}, data] }
        if len(data) + len(chunk) > 2097152
            throw HTTPError("HTTP request wire buffer too large")
        data = data + chunk

fn send_response(stream, method, response, close_after, timeout_ms)
    status: int32 = response["status"]
    body: bytes = response["body"]
    if status < 200 or status > 599
        throw HTTPError("expected a final HTTP status")
    if len(body) > 1048576
        throw HTTPError("HTTP response body too large")
    if (status == 204 or status == 205 or status == 304) and len(body) != 0
        throw HTTPError("body supplied for a bodyless HTTP status")
    head = "HTTP/1.1 " + string(status) + " \r\n"
    if close_after { head = head + "Connection: close\r\n" }
    if status != 204 and status != 304
        head = head + "Content-Length: " + string(len(body)) + "\r\n"
    wire = bytes(head + "\r\n")
    if method != "HEAD" { wire = wire + body }
    send_all(stream, wire, timeout_ms)

fn lower_ascii(text)
    result = []
    for octet in bytes(text)
        if octet >= 65 and octet <= 90 { octet = octet + 32 }
        append(result, octet)
    return string(bytes(result))

fn wants_close(request)
    for pair in request["headers"]
        if pair[0] == "connection"
            for option in split(pair[1], ",")
                if lower_ascii(trim(option)) == "close" { return true }
    return false

fn unconsumed(data, first)
    rest = []
    for i in first..len(data)
        append(rest, data[i])
    return bytes(rest)

fn respond(stream, handler, timeout_ms, max_requests)
    data = bytes([])
    for i in 0..max_requests
        result = []
        try
            result = read_request(stream, data, timeout_ms)
        catch e: HTTPError
            send_response(stream, "", {"status": 400, "body": bytes([])}, true, timeout_ms)
            return
        if result[0] == -1 { return }
        if result[0] != 0
            send_response(stream, "", {"status": result[0], "body": bytes([])}, true, timeout_ms)
            return
        request = result[1]
        close_after = i + 1 == max_requests or wants_close(request)
        response = handler(request)
        send_response(stream, request["method"], response, close_after, timeout_ms)
        if close_after { return }
        data = unconsumed(result[2], request["consumed"])

pub fn serve_session(listener: resource, handler: callable, timeout_ms: int32, max_requests: int32) -> none
    if max_requests < 1 or max_requests > 1024
        throw HTTPError("request limit must be from 1 through 1024")
    stream = accept(listener, timeout_ms)
    try
        respond(stream, handler, timeout_ms, max_requests)
    catch e: Error
        close(stream)
        throw e
    close(stream)

pub fn serve_once(listener: resource, handler: callable, timeout_ms: int32) -> none
    serve_session(listener, handler, timeout_ms, 1)
