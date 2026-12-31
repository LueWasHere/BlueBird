# error: uninitialized field
class Example
    init(flag)
        if flag { this.name = "ok" }
x = Example(false)
print("unreachable")
