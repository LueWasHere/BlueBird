# out: PublicError bad
fn translate -> none | !PublicError {
    try { throw InternalError("bad") }
    catch e: InternalError { throw PublicError(e.message) }
}
try { translate() }
catch e: PublicError { print(e.type, e.message) }
