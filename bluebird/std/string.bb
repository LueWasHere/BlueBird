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

# Byte offsets are half-open. Empty slices preserve the bytes type.
pub fn byte_slice(data: bytes, first: int64, last: int64) -> bytes
    if first < 0 or last < first or last > len(data) { throw ValueError("invalid slice bounds") }
    if first == 0 and last == len(data) { return data }
    output = []
    for i in first..last
        append(output, data[i])
    return bytes(output)

pub fn slice_text(text: string, first: int64, last: int64) -> string
    return string(byte_slice(bytes(text), first, last))

fn convert_case(text, first, last, shift)
    result = []
    for c in bytes(text)
        if c >= first and c <= last { c = c + shift }
        append(result, c)
    return string(bytes(result))

pub fn lower(text: string) -> string
    return convert_case(text, 65, 90, 32)

pub fn upper(text: string) -> string
    return convert_case(text, 97, 122, -32)

fn space(c)
    return c == 32 or (c >= 9 and c <= 13)

pub fn trim(text: string) -> string
    data = bytes(text)
    first = 0
    last = len(data)
    while first < last and space(data[first])
        first = first + 1
    while first < last and space(data[last - 1])
        last = last - 1
    return string(byte_slice(data, first, last))

pub fn split(text: string, separator: string) -> list
    if len(separator) == 0 { throw ValueError("empty separator") }
    parts = []
    first = 0
    i = 0
    while i < len(text)
        if matches(text, separator, i)
            append(parts, slice_text(text, first, i))
            i = i + len(separator)
            first = i
        else
            i = i + 1
    append(parts, slice_text(text, first, len(text)))
    return parts

pub fn join(parts: list, separator: string) -> string
    result = []
    glue = bytes(separator)
    for i in 0..len(parts)
        if i > 0
            for c in glue { append(result, c) }
        part: string = parts[i]
        for c in bytes(part) { append(result, c) }
    return string(bytes(result))

pub fn replace(text: string, old: string, replacement: string) -> string
    return join(split(text, old), replacement)

pub fn repeat(text: string, copies: int64) -> string
    if copies < 0 { throw ValueError("negative repetition count") }
    if len(text) == 0 { return "" }
    result = ""
    piece = text
    while copies > 0
        if copies % 2 == 1 { result = result + piece }
        copies = copies / 2
        if copies > 0 { piece = piece + piece }
    return result

pub fn repr(value) -> string
    return __repr(value)
