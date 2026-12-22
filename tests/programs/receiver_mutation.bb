# out: 5 5
class Counter
    pub n = 0
    fn add(delta)
        this.n = this.n + delta
        return this.n
c = Counter()
print(c.add(c.add(2) + 1), c.n)
