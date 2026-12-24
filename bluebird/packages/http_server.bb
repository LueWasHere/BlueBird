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

fn response_head(status, length, close_after)
    if status < 200 or status > 599
        throw HTTPError("expected a final HTTP status")
    if length < 0 or length > 1048576
        throw HTTPError("HTTP response body length out of range")
    if (status == 204 or status == 205 or status == 304) and length != 0
        throw HTTPError("body supplied for a bodyless HTTP status")
    head = "HTTP/1.1 " + string(status) + " \r\n"
    if close_after { head = head + "Connection: close\r\n" }
    if status != 204 and status != 304
        head = head + "Content-Length: " + string(length) + "\r\n"
    return bytes(head + "\r\n")

fn send_response(stream, method, response, close_after, timeout_ms)
    status: int32 = response["status"]
    body: bytes = response["body"]
    wire = response_head(status, len(body), close_after)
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


fn stream_head(stream, timeout_ms)
    data = bytes([])
    eof = false
    while true
        head = parse_request_head(data, eof)
        if head["complete"] { return [head, unconsumed(data, head["consumed"])] }
        chunk = receive(stream, 16384, timeout_ms)
        eof = len(chunk) == 0
        if eof and len(data) == 0 { return [] }
        data = data + chunk

fn consume_request(stream, head, buffered, consume, timeout_ms)
    left = head["length"]
    if left <= 0 { return }
    if len(buffered) > left
        octets = []
        for i in 0..left
            append(octets, buffered[i])
        buffered = bytes(octets)
    if len(buffered) > 0
        consume(head, buffered)
        left = left - len(buffered)
    while left > 0
        limit = left
        if limit > 16384 { limit = 16384 }
        chunk = receive(stream, limit, timeout_ms)
        if len(chunk) == 0 { throw HTTPError("truncated request body") }
        consume(head, chunk)
        left = left - len(chunk)

fn stream_response(stream, head, response, produce, timeout_ms)
    status: int32 = response["status"]
    length: int32 = response["length"]
    send_all(stream, response_head(status, length, true), timeout_ms)
    if head["method"] == "HEAD" { return }
    offset = 0
    while offset < length
        limit = length - offset
        if limit > 16384 { limit = 16384 }
        chunk: bytes = produce(head, offset, limit)
        if len(chunk) == 0 or len(chunk) > limit
            throw HTTPError("response producer returned an invalid chunk length")
        send_all(stream, chunk, timeout_ms)
        offset = offset + len(chunk)

fn respond_stream(stream, consume, handler, produce, timeout_ms)
    result = []
    try
        result = stream_head(stream, timeout_ms)
    catch e: HTTPError
        send_response(stream, "", {"status": 400, "body": bytes([])}, true, timeout_ms)
        return
    if len(result) == 0 { return }
    head = result[0]
    for field in head["headers"]
        if field[0] == "expect"
            send_response(stream, "", {"status": 417, "body": bytes([])}, true, timeout_ms)
            return
    if head["chunked"] or head["method"] == "CONNECT"
        send_response(stream, "", {"status": 501, "body": bytes([])}, true, timeout_ms)
        return
    consume_request(stream, head, result[1], consume, timeout_ms)
    response = handler(head)
    stream_response(stream, head, response, produce, timeout_ms)

pub fn serve_stream(listener: resource, consume: callable, handler: callable, produce: callable, timeout_ms: int32) -> none
    stream = accept(listener, timeout_ms)
    try
        respond_stream(stream, consume, handler, produce, timeout_ms)
    catch e: Error
        close(stream)
        throw e
    close(stream)
