fn matches(text, part, offset)
    if offset < 0 or offset + len(part) > len(text) { return false }
    for i in 0..len(part)
        if text[offset + i] != part[i] { return false }
    return true

pub fn starts_with(text: string, prefix: string) -> bool
    return matches(text, prefix, 0)

pub fn ends_with(text: string, suffix: string) -> bool
    return matches(text, suffix, len(text) - len(suffix))

pub fn find(text: string, part: string) -> int64
    for i in 0..len(text) + 1
        if matches(text, part, i) { return i }
    return -1

fn space(c)
    return c == " " or c == "\t" or c == "\r" or c == "\n"

pub fn trim(text: string) -> string
    first = 0
    last = len(text)
    while first < last and space(text[first])
        first = first + 1
    while first < last and space(text[last - 1])
        last = last - 1
    result = ""
    for i in first..last
        result = result + text[i]
    return result

pub fn split(text: string, separator: string) -> list
    if len(separator) == 0 { throw ValueError("empty separator") }
    parts = []
    part = ""
    i = 0
    while i < len(text)
        if matches(text, separator, i)
            append(parts, part)
            part = ""
            i = i + len(separator)
        else
            part = part + text[i]
            i = i + 1
    append(parts, part)
    return parts

pub fn join(parts: list, separator: string) -> string
    result = ""
    for i in 0..len(parts)
        if i > 0 { result = result + separator }
        result = result + parts[i]
    return result
