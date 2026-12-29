# out: 1 1 0
# out: 1 2 1
# out: ab ababcd ababcdababcd
# out: a b b
# out: -1 -3 -6 -2
# out: 10 20 100 200
# out: 3 7 30 70
# out: 15 63 5
# out: 21 6
# out: 11 22

# Short-circuit boolean control flow preserves side-effect order.
hits = 0
fn bump(flag)
    global hits = hits + 1
    return flag

if false and bump(true) { print("bad") }
a_hits = hits
if true or bump(false) { print(1, a_hits + 1, hits) }
if (not false) and (bump(true) and (false or bump(true))) { print(1, hits, 1) }

# String COW must copy when aliased and handle self-concat and indexing.
s = ""
for i in 0..2 { s = s + "ab" }
alias_s = s
s = s + "cd"
alias_s2 = s
s = s + s
print(alias_s[0] + alias_s[1], alias_s2, s)
print(alias_s[0], alias_s[1], alias_s2[3])

# Negative modulo, mod2, div2, and magic-modulo slow paths.
neg = -7
print(neg % 2, neg / 2, (-7 * 3 + 1) % 7, (-5) % 3)

# Inline constructors with primitive args vs nested object/list args.
class Pair
    init(x, y) { this.x = x; this.y = y }

class Child
    init(x, y, z)
        super(Pair, x, y)
        this.z = z

p1 = Pair(10, 20)
p2 = Pair(100, 200)
print(p1.x, p1.y, p2.x, p2.y)

# Polymorphic field IC miss across two classes with different field orders.
class Alt
    init(a, b) { this.y = b; this.x = a }

fn read_pair(obj)
    return obj.x + obj.y

a1 = Pair(1, 2)
a2 = Alt(3, 4)
a3 = Pair(10, 20)
a4 = Alt(30, 40)
print(read_pair(a1), read_pair(a2), read_pair(a3), read_pair(a4))

# Fused loops with break, continue, strided backedge, and countdown.
sum1 = 0
for i in 0..10
    if i == 6 { break }
    sum1 = sum1 + i

sum2 = 0
j = 0
while j <= 18
    sum2 = sum2 + j
    j = j + 3

k = 5
cnt = 0
while k > 0
    cnt = cnt + 1
    k = k - 1
print(sum1, sum2, cnt)

# Fused SUB_CALL_1 and ADD_RET_FAST recursion + leaf calls.
fn tri(n)
    if n <= 0 { return 0 }
    return n + tri(n - 1)

fn add2(u, v)
    return u + v

print(tri(6), add2(2, 4))

# Read-only instance and boxed slot fast-path fallbacks.
imut frozen = Pair(11, 22)
print(frozen.x, frozen.y)
