fn plus(a, b) { return a + b }
print(plus("blue", "bird"), plus(3, 4))
a = "old"
a = 10
print(a + a)
a = "new"
print(a + a)
try { throw ValueError("oops") }
catch e { print(plus("caught ", e), plus(e, "!")) }
