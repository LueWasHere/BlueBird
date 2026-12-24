from http import parse_request
from http import parse_request_head
from net import accept
from net import receive
from net import send_all
from net import close

fn read_request(stream, timeout_ms)
    data = bytes([])
    eof = false
    head_checked = false
    while true
        if not head_checked
            head = parse_request_head(data, eof)
            if head["complete"]
                for field in head["headers"]
                    if field[0] == "expect" { return [417, {}] }
                if head["method"] == "CONNECT" { return [501, {}] }
                head_checked = true
        if head_checked
            parsed = parse_request(data, eof)
            if parsed["complete"] { return [0, parsed] }
        chunk = receive(stream, 16384, timeout_ms)
        eof = len(chunk) == 0
        if len(data) + len(chunk) > 2097152
            throw HTTPError("HTTP request wire buffer too large")
        data = data + chunk

fn send_response(stream, method, response, timeout_ms)
    status: int32 = response["status"]
    body: bytes = response["body"]
    if status < 200 or status > 599
        throw HTTPError("expected a final HTTP status")
    if len(body) > 1048576
        throw HTTPError("HTTP response body too large")
    if (status == 204 or status == 205 or status == 304) and len(body) != 0
        throw HTTPError("body supplied for a bodyless HTTP status")
    head = "HTTP/1.1 " + string(status) + " \r\nConnection: close\r\n"
    if status != 204 and status != 304
        head = head + "Content-Length: " + string(len(body)) + "\r\n"
    wire = bytes(head + "\r\n")
    if method != "HEAD" { wire = wire + body }
    send_all(stream, wire, timeout_ms)

fn respond(stream, handler, timeout_ms)
    result = []
    try
        result = read_request(stream, timeout_ms)
    catch e: HTTPError
        send_response(stream, "", {"status": 400, "body": bytes([])}, timeout_ms)
        return
    if result[0] != 0
        send_response(stream, "", {"status": result[0], "body": bytes([])}, timeout_ms)
        return
    request = result[1]
    response = handler(request)
    send_response(stream, request["method"], response, timeout_ms)

pub fn serve_once(listener: resource, handler: callable, timeout_ms: int32) -> none
    stream = accept(listener, timeout_ms)
    try
        respond(stream, handler, timeout_ms)
    catch e: Error
        close(stream)
        throw e
    close(stream)
