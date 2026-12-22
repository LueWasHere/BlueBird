# out: 11 11 2
class Counter
    pub n = 1
    fn add(x)
        this.n = this.n + x
        return this.n
a = Counter()
r = ref a
fn replace()
    d = Counter()
    d.n = 2
    global r = d
    return 10
print(r.add(replace()), a.n, r.n)
