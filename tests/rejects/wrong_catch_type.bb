# error: expected error type
try { throw ValueError("oops") }
catch err: string { print(err) }
