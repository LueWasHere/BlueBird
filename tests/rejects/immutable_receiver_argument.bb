# error: immutable instance
class Counter
    pub n = 1
    fn add(x) { this.n = this.n + x }
imut a = Counter()
a.add(2)
