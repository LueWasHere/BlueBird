# out: 7 9
class Box
    init(value) { this.value = value }
Alias = Box
a = Alias(7)
b = Alias(9)
print(a.value, b.value)
