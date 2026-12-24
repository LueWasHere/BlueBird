from testlib import assert_equal
from testlib import assert_true
from std.string import find
from std.string import split
from std.string import starts_with

fn trace(stderr)
    frames = []
    for line in split(stderr, "\n")
        if starts_with(line, "  at ")
            append(frames, split(line, " (")[0])
    return frames

fn after(text, delimiter)
    offset = find(text, delimiter)
    assert_true(offset >= 0, "missing diagnostic delimiter")
    tail = ""
    for i in (offset + len(delimiter))..len(text) { tail = tail + text[i] }
    return tail

pub fn compare_runtime_error(direct, compiled, label, filename)
    source = string(direct["stderr"])
    image = string(compiled["stderr"])
    source_line = split(source, "\n")[0]
    image_line = split(image, "\n")[0]
    message = after(source_line, ": error: ")
    detail = after(after(image_line, ", pc "), ": ")
    assert_equal(split(detail, " [" + filename + ":")[0], message, label + ": error message")
    frames = trace(image)
    assert_true(len(frames) > 0, label + ": missing trace")
    source_frames = trace(source)
    assert_equal(len(frames), len(source_frames), label + ": trace depth")
    for i in 0..len(frames) { assert_equal(frames[i], source_frames[i], label + ": trace frame") }
