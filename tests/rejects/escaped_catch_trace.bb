# error: uncaught throw: first (ValueError)
fn first() { throw ValueError("first") }
fn second() { throw InputError("second") }
original = 0
saved = ref original
for i in 0..2
    try
        if i == 0 { first() }
        second()
    catch e
        if i == 0 { saved = ref e }
throw saved
