# out: 0 1
class Counter
    pub n = 0
    fn step { this.n = this.n + 1 }
a = Counter()
b = a
b.step()
print(a.n, b.n)
