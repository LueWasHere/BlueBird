# out: false true
fn f() { panic "wrong branch" }
print(false and f(), true or f())
