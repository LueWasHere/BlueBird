# out: 8
class Counter
    pub n = 0
    fn step { this.n = this.n + 1 }
class Box
    pub c = Counter()
b = Box()
b.c.n = 8
print(b.c.n)
