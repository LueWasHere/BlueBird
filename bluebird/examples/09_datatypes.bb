# An explicit annotation checks each assignment against the declared width.
population: Uint32 = 2,147,483,647
ratio: Ufloat64 = 1.00002
letter: char = 'A'
message: string = "hello"
enabled: bool = false
ready: bool = true

# Conditions require booleans. Compare numbers explicitly.
if ready and population > Uint32(0)
    print(population, ratio, letter, message, enabled, ready)
