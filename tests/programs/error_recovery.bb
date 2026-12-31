# out: KeyError missing dictionary key
# out: 0 2
# out: duplicate key
# out: 6 [7] [7]
# out: 5
# out: 4
# out: 4
# out: 3
# out: recovered 200
# out: [42]
# out: 100 ZeroDivisionError
fn get(d: dict) -> int64 | !KeyError
    return d["name"]

d = {"zero": 0}
try
    try { print(get(d)) }
    catch e: KeyError { throw e }
catch wrong: ValueError { print("wrong") }
catch e { print(e.type,e.message) }
d["name"] = 2
print(d["zero"],get(d))
k = "a"
try { print({k: 1, "a": 2}) }
catch e: KeyError { print(e.message) }

xs = [7]
r = ref xs
hits = 0
try { print(xs[-1]) }
catch e: IndexError { hits = hits + 1 }
try { xs[1] = 8 }
catch e: IndexError { hits = hits + 1 }
try { @r[1] = 9 }
catch e: IndexError { hits = hits + 1 }
try { print("a"[1]) }
catch e: IndexError { hits = hits + 1 }
try { print(bytes("a")[1]) }
catch e: IndexError { hits = hits + 1 }
try { print(xs[Uint64("18446744073709551615")]) }
catch e: IndexError { hits = hits + 1 }
print(hits,xs,r)
hits = 0
try { print(int32("12x")) }
catch e: ValueError { hits = hits + 1 }
try { print(char("é")) }
catch e: ValueError { hits = hits + 1 }
try { print(char("")) }
catch e: ValueError { hits = hits + 1 }
try { print(bytes([0,256])) }
catch e: ValueError { hits = hits + 1 }
try { print(int64("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa")) }
catch e: ValueError { hits = hits + 1 }
print(hits)
hits = 0
try { print(int8("128")) }
catch e: OverflowError { hits = hits + 1 }
try { print(Uint8(-1)) }
catch e: OverflowError { hits = hits + 1 }
try { print(float64("1e999")) }
catch e: OverflowError { hits = hits + 1 }
try { print(int64("999999999999999999999")) }
catch e: OverflowError { hits = hits + 1 }
print(hits)
hits = 0
try { print(9223372036854775807 + 1) }
catch e: OverflowError { hits = hits + 1 }
try { print(1e300 * 1e300) }
catch e: OverflowError { hits = hits + 1 }
try { print(sum([9223372036854775807,1])) }
catch e: OverflowError { hits = hits + 1 }
try { print(-9223372036854775808 / -1) }
catch e: OverflowError { hits = hits + 1 }
print(hits)
n = 0
hits = 0
try { print(1/n) }
catch e: ZeroDivisionError { hits = hits + 1 }
try { print(1%n) }
catch e: ZeroDivisionError { hits = hits + 1 }
try { print(1.0/float64(n)) }
catch e: ZeroDivisionError { hits = hits + 1 }
print(hits)
hits = 0
for i in 0..200
    try { print(xs[1]) }
    catch e: IndexError { hits = hits + 1 }
print("recovered",hits)

@r[0] = 42
print(xs)
fn divide(n) { return 100 / n }
answer = 0
for i in 0..500
    try { answer = divide(499 - i) }
    catch e: ZeroDivisionError { print(answer,e.type) }
