from net import receive
from net import receive_exact
from http_clock import monotonic_ms

# A single deadline covers every read. Never issue a read beyond the target.
pub fn receive_progress(stream: resource, size: int32, timeout_ms: int32) -> dict | !NetworkError
    if size < 0 or size > 1048576 { throw NetworkError("receive limit out of range") }
    if timeout_ms < 0 { throw NetworkError("timeout must be nonnegative") }
    deadline = monotonic_ms() + timeout_ms
    data = receive_exact(stream, 0, 0)
    status = "complete"
    message = ""
    while len(data) < size
        remaining = deadline - monotonic_ms()
        if remaining <= 0
            if len(data) > 0
                status = "timeout"
                message = "receive timed out"
                break
            remaining = 0
        try
            chunk = receive(stream, size - len(data), remaining)
            if len(chunk) == 0
                status = "eof"
                break
            data = data + chunk
        catch e: NetworkError
            message = e.message
            status = "error"
            if message == "receive timed out" { status = "timeout" }
            break
    return {"data": data, "complete": len(data) == size, "status": status, "message": message}
