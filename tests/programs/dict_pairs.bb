# out: some dict
# out: dict
# out: some
# out: a 1
# out: b 2
# out: outside 2 1
# out: 1 3
# out: a b
# out: 0
d = {"some": "dict"}
for key, value in d
    {}
for _, value in d
    {}
for key, _ in d
    {}
for key, value in d
    print(key,value)
for _, value in d
    print(value)
for key, _ in d
    print(key)
_ = "outside"
d = {"a": 1, "b": 2}
first = 0
for (key: string, value: int64 in d)
    if key == "a"
        first = ref value
        d["b"] = 99
        d["c"] = 3
    print(key,value)
counted = 0
for _, _ in d
    counted = counted + 1
    if counted == 2 { break }
print(_,counted,first)
total = 0
fn data()
    print(1,3)
    return {"a": 1, "b": 2}
keys_seen = ""
for k, v in data()
    if v == 1 { continue }
    keys_seen = k
for k, _ in {"a": 0}
    print(k,keys_seen)
for _, v in {} { total = total + v }
print(total)
# out: kept [1]
# out: kept [2]
# out: outside
# out: key 7
# out: 300
# out: 3
fn nested(d: dict)
    _ = "kept"
    for _, row in d
        for _, element in row
            print(_,element)
nested({"x": {"a": [1], "b": [2]}})
print(_)
for key in {"key": 7} { print(key,7) }
amount = 0
for i in 0..100
    for _, value in {"one": 1, "two": 2}
        amount = amount + value
print(amount)
try
    for _, value in {"k": 3}
        throw ValueError(string(value))
catch e: ValueError { print(e.message) }
