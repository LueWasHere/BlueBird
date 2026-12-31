# error: undeclared error type
fn lookup(d: dict) -> int64 | !ValueError
    return d["missing"]
try { print(lookup({})) }
catch e { print("unexpected") }
