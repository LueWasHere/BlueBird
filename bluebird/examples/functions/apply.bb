fn twice(n: int32) -> int32
    return n * 2

fn apply(operation: callable, value: int32) -> int32
    return operation(value)

operation = twice
print(apply(operation, 21))
operations = {"double": twice}
print(operations["double"](5))
