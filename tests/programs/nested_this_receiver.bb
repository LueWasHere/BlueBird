# out: 1
class Counter
    pub n = 0
    fn step { this.n = this.n + 1 }
class Box
    pub c = Counter()
    fn go { this.c.step() }
b = Box()
b.go()
print(b.c.n)
