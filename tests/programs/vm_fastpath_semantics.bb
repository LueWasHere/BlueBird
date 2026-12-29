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
# out: 35 8 64 11 59 80081
# out: 12 45 7.5 1 99
# out: [1, hi, 3, 4.5] [1.5, 2.5, 7, ok] 198
# out: 4950 987 100 42 caught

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

# Escape analysis + scalar replacement (SRA), nested value/COW semantics, and string COW growth.
fn sra_point_loop(n)
    acc = 0
    for i in 0..n
        pt = Pair(i, i + 1)
        pt.x = pt.x + 2
        pt = Pair(pt.y, pt.x)
        acc = acc + pt.x + pt.y
    return acc

fn sra_nested_cow()
    inner = Pair(7, 8)
    arr = [1, 2]
    wrap = Pair(inner, arr)
    inner.x = 99
    arr[0] = 88
    return wrap.x.x + wrap.y[0]

fn sra_list_loop(n)
    acc = 0
    for i in 0..n
        v = [i, i + 1, i + 2, i + 3]
        v[1] = 10
        acc = acc + v[0] + v[1] + v[3]
    return acc

fn make_escaped(a, b)
    pt = Pair(a, b)
    return pt

fn escaped_list_checks()
    xs = [1, 2, 3]
    append(xs, 4)
    idx = 2
    ys = [10, 20, 30]
    r = ref ys
    @r[1] = 25
    return xs[3] + ys[idx] + ys[1]

fn str_growth_cow()
    buf = ""
    for i in 0..40 { buf = buf + "ab" }
    snap = buf
    buf = buf + "Z"
    return len(snap) * 1000 + len(buf)

ep = make_escaped(5, 6)
print(sra_point_loop(5), sra_nested_cow(), sra_list_loop(4), ep.x + ep.y, escaped_list_checks(), str_growth_cow())

# Unboxed homogeneous lists: empty->i64, empty->f64, geometric growth, COW aliasing,
# mixed-type promotion via PUT and APPEND, bytes(list), and formatting.
fn unboxed_list_semantics()
    vi = []
    for i in 0..12 { append(vi, i) }
    sum_i = 0
    for i in 0..10 { sum_i = sum_i + vi[i] }

    vf = []
    append(vf, 1.5)
    append(vf, 2.5)
    append(vf, 3.5)
    sum_f = vf[0] + vf[1] + vf[2]

    orig = [1, 2, 3]
    alias_l = orig
    orig[0] = 99
    print(len(vi), sum_i, sum_f, alias_l[0], orig[0])

    # Promote i64 -> boxed via PUT and APPEND
    pi = [1, 2, 3]
    pi[1] = "hi"
    append(pi, 4.5)

    # Promote f64 -> boxed via APPEND and PUT
    pf = [1.5, 2.5]
    append(pf, 7)
    append(pf, "ok")

    # bytes() conversion from unboxed i64 list
    raw = bytes([65, 66, 67])
    print(pi, pf, raw[0] + raw[1] + raw[2])

unboxed_list_semantics()

# JIT OSR (>64 iters), call tiering (>16 calls), mid-loop deopt (type promotion,
# float arithmetic, modulo, string growth), and exception throw/catch from JITted code.
fn jit_fib(n)
    if n <= 1 { return n }
    return jit_fib(n - 1) + jit_fib(n - 2)

fn jit_deopt_throw(n)
    acc = 0
    for i in 0..n
        if i == 80 { throw "boom" }
        acc = acc + i
    return acc

fn jit_tiering_semantics()
    s = 0
    for i in 0..100 { s = s + i }
    xs = []
    for i in 0..100 { append(xs, i) }
    # Force mid-JIT deopt via mixed-type write on hot unboxed list
    xs[50] = "mid"
    caught = "none"
    try
        jit_deopt_throw(100)
    catch e
        caught = "caught"
    print(s, jit_fib(16), len(xs), xs[42], caught)

jit_tiering_semantics()
