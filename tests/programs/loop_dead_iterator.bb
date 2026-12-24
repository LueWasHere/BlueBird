# out: 4
# out: 34
# out: 3
# out: 4
# out: 6
# out: 7
# Dead loop iterators: the per-iteration reset/copy of an unreferenced,
# uncaptured iterator slot is unobservable, so the compiler may omit it.
# Each section below uses an iterator the body never reads.

# Plain counter body.
total = 0
for _ in 1..5
    total = total + 1
print(total)

# Parallel assignment body (iterative Fibonacci).
a = 0
b = 1
for _ in 1..10
    a, b = b, a + b
print(a)

# break exits early without touching the iterator.
count = 0
for _ in 1..10
    count = count + 1
    if count == 3 { break }
print(count)

# continue skips the rest of the body without touching the iterator.
sum = 0
for _ in 1..5
    sum = sum + 1
    if sum == 2 { continue }
print(sum)

# Nested loops: the outer iterator is dead, the inner one is used.
pairs = 0
for _ in 1..3
    for i in 1..3
        pairs = pairs + i
print(pairs)

# A dead iterator whose body writes through a reference to a local.
base = 0
r = ref base
for _ in 1..4
    @r = 7
print(base)
