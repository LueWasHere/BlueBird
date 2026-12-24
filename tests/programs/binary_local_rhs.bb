# out: 5 8
# out: 5 8
# out: 9
# out: 9
# out: 9
# out: 12
# out: 1
# out: ab
# out: 13
# out: 15
# Parallel assignment must snapshot the right-hand side before any store,
# even when both operands are plain local reads.
a: Uint64 = 0
b: Uint64 = 1
for _ in 1..6
    a, b = b, a + b
print(a, b)
# The sequential form has to agree with the parallel snapshot.
c: Uint64 = 0
d: Uint64 = 1
for _ in 1..6
    next = c + d
    c = d
    d = next
print(c, d)
# Chained additions keep left-to-right evaluation and grouping.
x: Uint64 = 2
y: Uint64 = 3
z: Uint64 = 4
print(x + y + z)
print(x + (y + z))
print((x + y) + z)
# A side effect on the left runs before the right operand is read.
calls = 0
fn note() -> Uint64
    global calls = calls + 1
    return 5
r: Uint64 = 7
print(note() + r)
print(calls)
# Non-numeric right operands keep their temporary (verifier guard).
s: string = "a"
t: string = "b"
print(s + t)
# Mixed-width numeric operands still add correctly.
i: int64 = 10
u: Uint64 = 3
print(i + u)
p: int32 = 7
q: int64 = 8
print(p + q)
