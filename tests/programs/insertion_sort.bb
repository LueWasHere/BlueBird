# out: [-1, 0, 3, 3, 8]
# out: [3, 8, 0, -1, 3]
fn sorted(xs)
    for i in 1..len(xs)
        key = xs[i]
        j = i
        while j > 0 and xs[j - 1] > key
            xs[j] = xs[j - 1]
            j = j - 1
        xs[j] = key
    return xs
xs = [3, 8, 0, -1, 3]
print(sorted(xs))
print(xs)
