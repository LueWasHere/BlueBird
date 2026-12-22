# out: 1 2 2
class Counter
    pub n = 0
    fn step { this.n = this.n + 1; return this.n }
class Box
    pub c = Counter()
b = Box()
print(b.c.step(), b.c.step(), b.c.n)
