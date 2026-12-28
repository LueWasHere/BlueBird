from std.string import find
from std.string import slice_text
from std.string import byte_slice
from std.string import lower
from std.string import split
from std.string import trim

# Parse one message from a caller-owned buffer. Incomplete input is retryable.
fn incomplete(eof)
    if eof { throw HTTPError("truncated message") }
    return {"complete": false, "consumed": 0}

pub fn connection_closes(message: dict) -> bool
    for pair in message["headers"]
        if pair[0] == "connection"
            for option in split(pair[1], ",")
                if lower(trim(option)) == "close" { return true }
    return false

fn line_end(data, first, max_size)
    i = first
    while i < len(data)
        if i - first > max_size { throw HTTPError("line too long") }
        if data[i] == 10 { throw HTTPError("expected CRLF") }
        if data[i] == 13
            if i + 1 == len(data) { return -1 }
            if data[i + 1] != 10 { throw HTTPError("expected CRLF") }
            return i
        i = i + 1
    if i - first > max_size { throw HTTPError("line too long") }
    return -1

fn token(c)
    return (c >= 48 and c <= 57) or (c >= 65 and c <= 90) or (c >= 97 and c <= 122) or c == 33 or (c >= 35 and c <= 39) or c == 42 or c == 43 or c == 45 or c == 46 or c == 94 or c == 95 or c == 96 or c == 124 or c == 126

fn field(data, first, last)
    colon = first
    while colon < last and token(data[colon])
        colon = colon + 1
    if colon == first or colon == last or data[colon] != 58
        throw HTTPError("invalid header name")
    a = colon + 1
    b = last
    while a < b and (data[a] == 32 or data[a] == 9)
        a = a + 1
    while b > a and (data[b - 1] == 32 or data[b - 1] == 9)
        b = b - 1
    for i in a..b
        c = data[i]
        if (c < 32 and c != 9) or c == 127 { throw HTTPError("invalid header value") }
    return [lower(string(byte_slice(data, first, colon))), string(byte_slice(data, a, b))]

fn fields(data, first, trailers)
    headers = []
    pos = first
    while true
        stop = line_end(data, pos, 8192)
        if stop < 0
            if len(data) - first > 32768 { throw HTTPError("header section too large") }
            return [false, 0, []]
        if stop + 2 - first > 32768 { throw HTTPError("header section too large") }
        if stop == pos { return [true, pos + 2, headers] }
        if len(headers) >= 100 { throw HTTPError("too many headers") }
        pair = field(data, pos, stop)
        name = pair[0]
        if trailers and (name == "content-length" or name == "transfer-encoding" or name == "host" or name == "connection" or name == "trailer" or
            name == "content-type" or name == "content-encoding" or name == "content-range" or
            name == "authorization" or name == "proxy-authorization" or name == "www-authenticate" or
            name == "proxy-authenticate" or name == "cookie" or name == "set-cookie" or
            name == "cache-control" or name == "max-forwards" or name == "expect" or
            name == "range" or name == "if-match" or name == "if-none-match" or
            name == "if-range" or name == "if-modified-since" or name == "if-unmodified-since" or
            name == "vary" or name == "expires" or name == "date" or name == "age" or
            name == "content-language" or name == "content-location" or name == "content-disposition" or
            name == "upgrade" or name == "te" or name == "location" or name == "retry-after")
            throw HTTPError("forbidden trailer field")
        append(headers, pair)
        pos = stop + 2

fn request_line(data, stop)
    a = 0
    while a < stop and token(data[a])
        a = a + 1
    if a == 0 or a == stop or data[a] != 32 { throw HTTPError("invalid method") }
    b = a + 1
    while b < stop and data[b] != 32
        if data[b] < 33 or data[b] > 126 { throw HTTPError("invalid target") }
        b = b + 1
    if b == a + 1 or b == stop { throw HTTPError("invalid request line") }
    version = string(byte_slice(data, b + 1, stop))
    if version == "HTTP/1.0" { throw HTTPError("unsupported HTTP version") }
    if version != "HTTP/1.1" { throw HTTPError("invalid request line") }
    method = string(byte_slice(data, 0, a))
    target = string(byte_slice(data, a + 1, b))
    if find(target, "#") >= 0 { throw HTTPError("fragment in request target") }
    if target == "*" and method != "OPTIONS" { throw HTTPError("invalid asterisk target") }
    if target == "*" or target[0] == "/" or method == "CONNECT"
        return {"method": method, "target": target, "authority": ""}
    scheme = find(target, "://")
    if scheme < 0 { throw HTTPError("invalid target form") }
    protocol = lower(slice_text(target, 0, scheme))
    if protocol != "http" and protocol != "https" { throw HTTPError("unsupported target scheme") }
    first = scheme + 3
    last = first
    while last < len(target) and target[last] != "/" and target[last] != "?"
        if target[last] == "@" or target[last] == "," or target[last] == "\\"
            throw HTTPError("invalid target authority")
        last = last + 1
    if first == last { throw HTTPError("missing target authority") }
    host = slice_text(target, first, last)
    path = slice_text(target, last, len(target))
    if len(path) == 0 or path[0] == "?" { path = "/" + path }
    return {"method": method, "target": path, "authority": host}

fn response_line(data, stop)
    if stop < 12 or byte_slice(data, 0, 9) != bytes("HTTP/1.1 ") or (stop > 12 and data[12] != 32)
        throw HTTPError("invalid status line")
    status = 0
    for i in 9..12
        if data[i] < 48 or data[i] > 57 { throw HTTPError("invalid status code") }
        status = status * 10 + data[i] - 48
    if status < 100 or status > 599 { throw HTTPError("invalid status code") }
    if stop == 12 { return {"status": status, "reason": ""} }
    for i in 13..stop
        c = data[i]
        if (c < 32 and c != 9) or c == 127 { throw HTTPError("invalid reason phrase") }
    return {"status": status, "reason": string(byte_slice(data, 13, stop))}

fn content_length(text, metadata)
    data = bytes(text)
    if len(data) == 0 { throw HTTPError("missing body length") }
    result = 0
    for c in data
        n = -1
        if c >= 48 and c <= 57 { n = c - 48 }
        if n < 0 { throw HTTPError("invalid body length") }
        if not metadata
            result = result * 10 + n
            if result > 1048576 { throw HTTPError("body too large") }
    return result

fn framing(headers, request, metadata)
    length = -1
    chunked = false
    host = false
    for pair in headers
        name = pair[0]
        value = pair[1]
        if name == "host" and request
            if host or len(value) == 0 { throw HTTPError("invalid Host") }
            for octet in bytes(value)
                if octet <= 32 or octet == 44 or octet >= 127
                    throw HTTPError("invalid Host")
            host = true
        if name == "content-length"
            if length >= 0 { throw HTTPError("duplicate Content-Length") }
            length = content_length(value, metadata)
        if name == "transfer-encoding"
            if chunked or len(value) == 0 or (not metadata and lower(value) != "chunked")
                throw HTTPError("unsupported Transfer-Encoding")
            chunked = true
    if request and not host { throw HTTPError("missing Host") }
    if chunked and length >= 0 { throw HTTPError("ambiguous message framing") }
    return [length, chunked]

fn hex_value(c)
    if c >= 48 and c <= 57 { return c - 48 }
    if c >= 65 and c <= 70 { return c - 55 }
    if c >= 97 and c <= 102 { return c - 87 }
    return -1

fn skip_ows(data, pos, end)
    while pos < end and (data[pos] == 32 or data[pos] == 9)
        pos = pos + 1
    return pos

fn quoted_end(data, pos, end)
    while pos < end
        c = data[pos]
        if c == 34 { return pos + 1 }
        if c == 92
            pos = pos + 1
            if pos == end { break }
            c = data[pos]
        if (c < 32 and c != 9) or c == 127
            throw HTTPError("invalid chunk extension value")
        pos = pos + 1
    throw HTTPError("unterminated chunk extension value")

fn chunk_size(data, first, end)
    pos = first
    size = 0
    while pos < end
        n = hex_value(data[pos])
        if n < 0 { break }
        size = size * 16 + n
        if size > 1048576 { throw HTTPError("body too large") }
        pos = pos + 1
    if pos == first { throw HTTPError("missing chunk size") }
    while pos < end
        pos = skip_ows(data, pos, end)
        if pos == end or data[pos] != 59 { throw HTTPError("invalid chunk extension") }
        pos = skip_ows(data, pos + 1, end)
        name = pos
        while pos < end and token(data[pos])
            pos = pos + 1
        if pos == name { throw HTTPError("missing chunk extension name") }
        equals = skip_ows(data, pos, end)
        if equals < end and data[equals] == 61
            pos = skip_ows(data, equals + 1, end)
            if pos < end and data[pos] == 34
                pos = quoted_end(data, pos + 1, end)
            else
                value = pos
                while pos < end and token(data[pos])
                    pos = pos + 1
                if pos == value { throw HTTPError("missing chunk extension value") }
    return size

pub fn parse_chunk_head(data: bytes, eof: bool) -> dict
    stop = line_end(data, 0, 128)
    if stop < 0 { return incomplete(eof) }
    size = chunk_size(data, 0, stop)
    return {"complete": true, "consumed": stop + 2, "size": size}

pub fn parse_trailer_section(data: bytes, eof: bool) -> dict
    result = fields(data, 0, true)
    if not result[0] { return incomplete(eof) }
    return {"complete": true, "consumed": result[1], "trailers": result[2]}

fn chunks(data, pos, eof)
    octets = []
    count = 0
    while true
        stop = line_end(data, pos, 128)
        if stop < 0 { return incomplete(eof) }
        size = chunk_size(data, pos, stop)
        pos = stop + 2
        if size == 0
            tail = fields(data, pos, true)
            if not tail[0] { return incomplete(eof) }
            return {"complete": true, "consumed": tail[1], "body": bytes(octets), "trailers": tail[2]}
        count = count + 1
        if count > 4096 { throw HTTPError("too many chunks") }
        if len(octets) + size > 1048576 { throw HTTPError("body too large") }
        end = pos + size
        if end + 2 > len(data) { return incomplete(eof) }
        if data[end] != 13 or data[end + 1] != 10 { throw HTTPError("invalid chunk terminator") }
        for i in pos..end
            append(octets, data[i])
        pos = end + 2

fn parse_head(data, request, eof)
    stop = line_end(data, 0, 8192)
    if stop < 0 { return incomplete(eof) }
    result = {}
    if request { result = request_line(data, stop) }
    else { result = response_line(data, stop) }
    section = fields(data, stop + 2, false)
    if not section[0] { return incomplete(eof) }
    headers = section[2]
    if request and len(result["authority"]) > 0
        # Check the wire Host cardinality first, then use the URI authority.
        framing(headers, true, false)
        for i in 0..len(headers)
            if headers[i][0] == "host" { headers[i] = ["host", result["authority"]] }
    result["headers"] = headers
    result["consumed"] = section[1]
    result["complete"] = true
    return result

fn response_frame(result, method)
    status = result["status"]
    if method == "CONNECT" and status >= 200 and status < 300
        return [0, false]
    forbidden = status < 200 or status == 204
    bodyless = method == "HEAD" or forbidden or status == 304
    frame = framing(result["headers"], false, bodyless)
    if status == 204 and not frame[1]
        for pair in result["headers"]
            if pair[0] == "content-length" and content_length(pair[1], false) != 0
                throw HTTPError("nonzero body length on 204")
        return [0, false]
    if forbidden and (frame[0] >= 0 or frame[1])
        throw HTTPError("framing header on bodyless response")
    if bodyless { return [0, false] }
    return frame

pub fn parse_response_head(data: bytes, request_method: string, eof: bool) -> dict
    result = parse_head(data, false, eof)
    if result["complete"]
        frame = response_frame(result, request_method)
        result["length"] = frame[0]
        result["chunked"] = frame[1]
    return result

fn parse(data, method, request, eof)
    result = parse_head(data, request, eof)
    if not result["complete"] { return result }
    start = result["consumed"]
    frame = []
    if request { frame = framing(result["headers"], true, false) }
    else { frame = response_frame(result, method) }
    length = frame[0]
    chunked = frame[1]
    if chunked
        decoded = chunks(data, start, eof)
        if not decoded["complete"] { return decoded }
        result["body"] = decoded["body"]
        result["trailers"] = decoded["trailers"]
        result["consumed"] = decoded["consumed"]
    else
        if length < 0
            if request { length = 0 }
            else
                length = len(data) - start
                if length > 1048576 { throw HTTPError("body too large") }
                if not eof { return incomplete(false) }
        if start + length > len(data) { return incomplete(eof) }
        result["body"] = byte_slice(data, start, start + length)
        result["trailers"] = []
        result["consumed"] = start + length
    result["complete"] = true
    return result

pub fn parse_request_head(data: bytes, eof: bool) -> dict
    result = parse_head(data, true, eof)
    if result["complete"]
        frame = framing(result["headers"], true, false)
        result["length"] = frame[0]
        result["chunked"] = frame[1]
    return result

pub fn parse_request(data: bytes, eof: bool) -> dict
    return parse(data, "", true, eof)

pub fn parse_response(data: bytes, request_method: string, eof: bool) -> dict
    return parse(data, request_method, false, eof)

# Receive adapters own the input list. Keep only scalar cursor state between
# reads so appending to the list never forces a copy of an earlier fragment.
pub fn scan_head(input: list, cursor: int64, eof: bool) -> int64
    i = cursor
    while i < len(input)
        if i >= 40962 { throw HTTPError("header section too large") }
        if input[i] == 10
            if i == 0 or input[i - 1] != 13 { throw HTTPError("expected CRLF") }
            if i >= 3 and input[i - 2] == 10 and input[i - 3] == 13 { return i + 1 }
        i = i + 1
    if eof { throw HTTPError("truncated message") }
    return -1

# State: start of next size line, number of nonzero chunks, total body
# bytes, last trailer scan offset. A negative offset denotes chunk data.
pub fn body_progress(input: list, head: dict, prior: list, eof: bool) -> list
    first = head["consumed"]
    if not head["chunked"]
        length = head["length"]
        if length < 0
            if len(input) - first > 1048576 { throw HTTPError("body too large") }
            return [eof, []]
        if first + length <= len(input) { return [true, []] }
        if eof { throw HTTPError("truncated message") }
        return [false, []]
    state = prior
    if len(state) == 0 { state = [first, 0, 0, -1] }
    pos = state[0]
    count = state[1]
    total = state[2]
    scan = state[3]
    while scan < 0
        if pos > len(input)
            if eof { throw HTTPError("truncated chunk") }
            return [false, [pos, count, total, -1]]
        if count > 0 and (input[pos - 2] != 13 or input[pos - 1] != 10)
            throw HTTPError("invalid chunk terminator")
        stop = line_end(input, pos, 128)
        if stop < 0
            if eof { throw HTTPError("truncated chunk header") }
            return [false, [pos, count, total, -1]]
        size = chunk_size(input, pos, stop)
        pos = stop + 2
        if size == 0
            scan = pos
        else
            total = total + size
            count = count + 1
            if total > 1048576 { throw HTTPError("body too large") }
            if count > 4096 { throw HTTPError("too many chunks") }
            pos = pos + size + 2
    while scan < len(input)
        if scan + 1 - pos > 32768 { throw HTTPError("header section too large") }
        if input[scan] == 10 and scan > pos and input[scan - 1] == 13
            if scan == pos + 1 or (scan >= pos + 3 and input[scan - 2] == 10 and input[scan - 3] == 13)
                return [true, []]
        scan = scan + 1
    if eof { throw HTTPError("truncated trailers") }
    return [false, [pos, count, total, scan]]
