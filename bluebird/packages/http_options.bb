from http_client import timed_exchange
from http_clock import monotonic_ms

fn follow(method,host,port,target,body,headers,timeout_ms,redirects,secure,ca_file)
    if timeout_ms <= 0 { throw NetworkError("a positive HTTP timeout is required") }
    if redirects < 0 or redirects > 8 { throw HTTPError("redirect limit must be 0 through 8") }
    if redirects > 0 and ((method != "GET" and method != "HEAD") or len(body) != 0)
        throw HTTPError("redirects require a bodyless GET or HEAD")
    deadline = monotonic_ms() + timeout_ms
    remaining = redirects
    while true
        response = timed_exchange(method,host,port,target,body,headers,deadline,monotonic_ms,secure,ca_file)
        if redirects == 0 or not contains([301,302,303,307,308],response["status"]) { return response }
        location = ""
        found = false
        for field in response["headers"]
            if field[0] == "location"
                if found { throw HTTPError("multiple redirect locations") }
                found = true
                location = field[1]
        if not found { return response }
        if remaining == 0 { throw HTTPError("redirect limit reached") }
        if not starts_with(location,"/") or starts_with(location,"//")
            throw HTTPError("redirect requires a same-origin path")
        target = location
        remaining = remaining - 1

pub fn request_options(method: string, host: string, port: int32, target: string, body: bytes, headers: dict, timeout_ms: int32, redirects: int32) -> dict
    return follow(method,host,port,target,body,headers,timeout_ms,redirects,false,"")

pub fn request_tls_options(method: string, host: string, port: int32, target: string, body: bytes, headers: dict, ca_file: string, timeout_ms: int32, redirects: int32) -> dict
    return follow(method,host,port,target,body,headers,timeout_ms,redirects,true,ca_file)
