# out: LookupError lost
try {
    try { throw LookupError("lost") }
    catch err { throw err }
} catch wrong: InputError { print("wrong") }
catch err: LookupError { print(err.type, err.message) }
