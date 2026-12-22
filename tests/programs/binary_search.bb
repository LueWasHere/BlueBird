# out: 0 3 -1 -1
fn locate(xs: list, x)
    low = 0
    high = len(xs)
    while low < high
        mid = low + (high - low) / 2
        if xs[mid] == x { return mid }
        if xs[mid] < x { low = mid + 1 }
        else { high = mid }
    return -1
xs = [3, 5, 7, 9]
print(locate(xs, 3), locate(xs, 9), locate(xs, 4), locate([], 7))
