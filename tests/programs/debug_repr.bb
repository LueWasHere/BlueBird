# out: [""] [] ["a, b"] ["a", "b"]
# out: {"a": ["\n", "\"", "\\"]}
# out: [a, b]
from std.string import repr
print(repr([""]),repr([]),repr(["a, b"]),repr(["a","b"]))
print(repr({"a":["\n","\"","\\"]}))
print(["a, b"])
