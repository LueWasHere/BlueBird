# out: 1
class Counter
    pub n = 0
    fn step { this.n = this.n + 1 }
class Box
    pub c = Counter()
b = Box()
b.c.step()
print(b.c.n)
