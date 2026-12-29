from http import parse_request
from http import parse_response

fn expect(ok)
    if not ok { panic ValueError("HTTP assertion failed") }

fn bad_request(wire)
    try { parse_request(bytes(wire), true) }
    catch e: HTTPError { return }
    panic ValueError("invalid request accepted")

fn bad_response(wire)
    try { parse_response(bytes(wire), "GET", true) }
    catch e: HTTPError { return }
    panic ValueError("invalid response accepted")

head = bytes("POST /submit HTTP/1.1\r\nHost: local\r\nContent-Length: 3\r\nX-Tag: a\r\nX-Tag: b\r\n\r\n")
expect(not parse_request(head, false)["complete"])
r = parse_request(head + bytes([0, 255, 65]) + bytes("next"), false)
expect(r["complete"] and r["method"] == "POST" and r["target"] == "/submit")
expect(r["headers"][0][0] == "host" and r["headers"][3][1] == "b")
expect(r["body"] == bytes([0, 255, 65]) and r["consumed"] == len(head) + 3)

chunked = bytes("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n2 ; note = \"a;b\"\r\nhi\r\n1;x=y\r\n!\r\n0;done\r\nX-End: yes\r\n\r\n")
prefix = bytes([])
for octet in chunked
    expect(not parse_response(prefix, "GET", false)["complete"])
    prefix = prefix + bytes([octet])
r = parse_response(prefix + bytes("next"), "GET", false)
expect(r["status"] == 200 and r["reason"] == "OK" and r["body"] == bytes("hi!"))
expect(r["consumed"] == len(prefix) and r["trailers"][0][0] == "x-end")

close_wire = bytes("HTTP/1.1 200 OK\r\n\r\nraw")
expect(not parse_response(close_wire, "GET", false)["complete"])
expect(parse_response(close_wire, "GET", true)["body"] == bytes("raw"))
expect(parse_response(close_wire, "HEAD", false)["consumed"] == len(close_wire) - 3)
expect(parse_response(bytes("HTTP/1.1 204 No Content\r\n\r\n"), "GET", false)["complete"])
expect(parse_response(bytes("HTTP/1.1 200 OK\r\n\r\ntunnel"), "CONNECT", false)["consumed"] == 19)

head_reply = bytes("HTTP/1.1 200 OK\r\nContent-Length: 9999999999999999999999\r\n\r\n")
expect(parse_response(head_reply, "HEAD", false)["consumed"] == len(head_reply))
cached = bytes("HTTP/1.1 304 Not Modified\r\nContent-Length: 2097152\r\n\r\n")
expect(parse_response(cached, "GET", false)["consumed"] == len(cached))
tunnel = bytes("HTTP/1.1 200 OK\r\nContent-Length: 9999999\r\nTransfer-Encoding: chunked\r\n\r\n")
expect(parse_response(tunnel + bytes("tunnel"), "CONNECT", false)["consumed"] == len(tunnel))
bad_response("HTTP/1.1 200 OK\r\nContent-Length: 9999999999999999999999\r\n\r\n")

bad_request("GET / HTTP/1.1\r\n\r\n")
bad_request("GET / HTTP/1.1\r\nHost: a\r\nHost: b\r\n\r\n")
bad_request("GET / HTTP/1.1\nHost: a\n\n")
bad_request("POST / HTTP/1.1\r\nHost: a\r\nContent-Length: 1\r\nContent-Length: 1\r\n\r\nx")
bad_request("POST / HTTP/1.1\r\nHost: a\r\nContent-Length: 1\r\nTransfer-Encoding: chunked\r\n\r\n")
bad_request("POST / HTTP/1.1\r\nHost: a\r\nContent-Length: 1048577\r\n\r\n")
bad_request("POST / HTTP/1.1\r\nHost: a\r\nContent-Length: 3\r\n\r\nx")
expect(parse_response(bytes("HTTP/1.1 204 No Content\r\nContent-Length: 0\r\n\r\n"), "GET", false)["complete"])
bad_response("HTTP/1.1 204 No Content\r\nContent-Length: 1\r\n\r\n")
expect(parse_response(bytes("HTTP/1.1 200\r\nContent-Length: 0\r\n\r\n"), "GET", false)["reason"] == "")
expect(parse_response(bytes("HTTP/1.1 304\r\nTransfer-Encoding: gzip, chunked\r\n\r\n"), "GET", false)["complete"])
absolute = parse_request(bytes("GET http://example.test:81/q?x HTTP/1.1\r\nHost: other.test\r\n\r\n"), true)
expect(absolute["headers"][0][1] == "example.test:81" and absolute["target"] == "/q?x")
bad_request("GET * HTTP/1.1\r\nHost: a\r\n\r\n")
bad_request("GET /#fragment HTTP/1.1\r\nHost: a\r\n\r\n")
expect(parse_request(bytes("OPTIONS * HTTP/1.1\r\nHost: a\r\n\r\n"), true)["complete"])
bad_request("GET / HTTP/1.1\r\nHost: alpha,beta\r\n\r\n")
bad_response("HTTP/1.1 200 OK\r\nTransfer-Encoding: gzip, chunked\r\n\r\n")
for field in ["Range", "Content-Type", "Set-Cookie", "Cache-Control", "Expect", "TE", "Content-Encoding"]
    bad_response("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n" + field + ": value\r\n\r\n")
bad_response("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n0\r\nContent-Length: 0\r\n\r\n")
bad_response("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n1;=bad\r\nx\r\n0\r\n\r\n")
bad_response("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n1;x=\"unterminated\r\nx\r\n0\r\n\r\n")
print("HTTP cases passed")
