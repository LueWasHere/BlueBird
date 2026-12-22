# error: uncaught throw: out
fn f { try { return 1 } catch e {} }
f()
throw "out"
