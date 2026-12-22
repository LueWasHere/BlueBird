# out: 1 2
class Counter
    pub n = 1
    fn get(x) { return this.n }
c = Counter()
fn replace()
    d = Counter()
    d.n = 2
    global c = d
    return 0
print(c.get(replace()), c.n)
