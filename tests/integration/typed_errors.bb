fn bad -> none | !InputError
    throw InputError("bad input")

try {
    try { bad() }
    catch wrong: ValueError { print("wrong") }
} catch reason: InputError {
    print(reason.type, reason.message)
} catch other { print("fallback") }

try
    throw ValueError("value")
catch e: InputError
    print("wrong")
catch e: ValueError
    print(e.type, e.message)
catch e
    print("wrong")

try { throw "text" } catch e: Error { print(e.type, e.message) }
fn build() -> LookupError { return LookupError("gone") }
err: Error = build()
try { throw err } catch e: LookupError { print(e.message) }
fn handled -> none | !InputError
    try { throw ValueError("local") }
    catch err: ValueError { print(err.message) }
handled()
