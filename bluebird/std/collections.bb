pub fn contains(items: list, value) -> bool
    for item in items
        if item == value { return true }
    return false

pub fn count(items: list, value) -> int64
    matches = 0
    for item in items
        if item == value { matches = matches + 1 }
    return matches

pub fn reverse(items: list) -> list
    result = []
    for i in 0..len(items)
        append(result, items[len(items) - 1 - i])
    return result

pub fn sum(items: list)
    if len(items) == 0 { return 0 }
    total = items[0]
    for i in 1..len(items)
        total = total + items[i]
    return total
