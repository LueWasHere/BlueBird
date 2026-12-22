# out: 7 1 7
class Counter
    value: int32 = 1
    fn add(n) { this.value = this.value + n }
a = Counter()
b = a
c = ref a
c.add(6)
print(a.value, b.value, c.value)
