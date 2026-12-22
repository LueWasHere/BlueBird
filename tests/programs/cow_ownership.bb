# Regression tests for copy-on-write collection ownership (refs counting).
#
# These exercise the in-place mutation fast path (refs == 1) and the
# copy fallback (refs > 1), plus aliasing through ref boxes.
# out: [1, 2, 3, 4, 5]
# out: 5
# out: [10, 2, 3, 4, 5]
# out: {x: 9, y: 2}
# out: [1, 2, 3]
# out: [1, 2, 3, 4]
# out: [99, 2, 3]
# out: [1, 2, 3, 4]
# out: {k: 1}
# out: {k: 2}
# out: [1, 2, 3]
# out: [7, 2, 3]
# out: {a: 1}
# out: [[1, 2], [3, 4]]
# out: [1, 2, 5]
# out: [1, 2]
# out: [1, 2, 99]
# out: [1, 2, 3, 4]
# out: 100
# out: 0
# out: 99
# out: 50
# out: 49
# out: [1, 2, 3]
# out: [1, 42, 3]
# out: [1, 2, 3]
# out: [1, 2, 3, 10, 20, 30]

# --- exclusive list: in-place append must be visible everywhere ---
a = [1, 2, 3]
append(a, 4)
append(a, 5)
print(a)
print(len(a))
a[0] = 10
print(a)

# --- exclusive dict: in-place update visible ---
d = {"x": 1}
d["y"] = 2
d["x"] = 9
print(d)

# --- aliased list: mutation must copy, original unchanged ---
b = [1, 2, 3]
c = b
append(c, 4)
print(b)
print(c)
b[0] = 99
print(b)
print(c)

# --- aliased dict: mutation must copy ---
e = {"k": 1}
f = e
f["k"] = 2
print(e)
print(f)

# --- ref box aliasing: writes through the box are visible ---
g = [1, 2]
r = ref g
append(@r, 3)
print(g)
@r[0] = 7
print(g)

# --- ref box to dict ---
h = {"a": 1}
s = ref h
s["b"] = 2
print(h)

# --- nested collections: inner list shared, outer exclusive ---
outer = [[1, 2], [3, 4]]
inner0 = outer[0]
append(inner0, 5)
print(outer)
print(inner0)

# --- function argument mutation (caller unaffected: COW copy) ---
fn mutate(x)
    append(x, 99)
    return x
arg = [1, 2]
result = mutate(arg)
print(arg)
print(result)

# --- function returning a fresh collection ---
fn make()
    return [1, 2, 3]
fresh = make()
append(fresh, 4)
print(fresh)

# --- geometric growth: many appends on an exclusive list ---
fn fill(n)
    acc = []
    for i in 0..n
        append(acc, i)
    return acc
filled = fill(100)
print(len(filled))
print(filled[0])
print(filled[99])

# --- dict growth ---
grow = {}
for i in 0..50
    grow["k" + string(i)] = i
print(len(grow))
print(grow["k49"])

# --- copy then mutate: original preserved ---
src = [1, 2, 3]
dst = src
dst[1] = 42
print(src)
print(dst)

# --- iteration while mutating (snapshot semantics) ---
it = [1, 2, 3]
it2 = it
for v in it
    append(it2, v * 10)
print(it)
print(it2)
