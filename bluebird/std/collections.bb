pub fn contains(items: list, value) -> bool
    for item in items
        if __search_equal(item, value) { return true }
    return false

pub fn count(items: list, value) -> int64
    matches = 0
    for item in items
        if __search_equal(item, value) { matches = matches + 1 }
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

pub fn keys(d: dict) -> list
    return __dict_keys(d)

pub fn values(d: dict) -> list
    result = []
    for _, value in d { append(result, value) }
    return result

pub fn items(d: dict) -> list
    result = []
    for key, value in d { append(result, [key, value]) }
    return result

pub fn has_key(d: dict, key: string) -> bool
    for k in d
        if k == key { return true }
    return false

pub fn get(d: dict, key: string, fallback)
    for k, value in d
        if k == key { return value }
    return fallback

pub fn sum_from(items: list, seed)
    total = seed
    for item in items { total = total + item }
    return total
