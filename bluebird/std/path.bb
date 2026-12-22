from std.string import ends_with
from std.string import starts_with

fn end_index(path)
    end = len(path)
    while end > 1 and path[end - 1] == "/"
        end = end - 1
    return end

fn segment(path, start, end)
    part = ""
    for i in start..end
        part = part + path[i]
    return part

pub fn basename(path: string) -> string
    end = end_index(path)
    if end == 1 and path[0] == "/" { return "/" }
    start = end
    while start > 0 and path[start - 1] != "/"
        start = start - 1
    return segment(path, start, end)

pub fn dirname(path: string) -> string
    end = end_index(path)
    while end > 0 and path[end - 1] != "/"
        end = end - 1
    if end == 0 { return "." }
    while end > 1 and path[end - 1] == "/"
        end = end - 1
    return segment(path, 0, end)

pub fn join_path(base: string, child: string) -> string
    if len(base) == 0 or starts_with(child, "/") { return child }
    if len(child) == 0 { return base }
    if ends_with(base, "/") { return base + child }
    return base + "/" + child
