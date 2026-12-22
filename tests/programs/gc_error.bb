# out: SavedError retained!
try { throw SavedError("retained" + "!") }
catch err {
    for i in 0..3000 { junk = ["lost", i] }
    print(err.type, err.message)
}
