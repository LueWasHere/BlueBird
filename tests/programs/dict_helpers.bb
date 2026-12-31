# out: [a, b, c] [0, false, 3] [[a, 0], [b, false], [c, 3]]
# out: true false false 42
# out: [] [] []
from std.collections import keys
from std.collections import values
from std.collections import items
from std.collections import has_key
from std.collections import get
d = {"a": 0, "b": false, "c": 3}
print(keys(d),values(d),items(d))
print(has_key(d,"b"),has_key(d,"z"),get(d,"b",42),get(d,"z",42))
print(keys({}),values({}),items({}))
