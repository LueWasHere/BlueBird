# out: 3 0
# out: 4 4
class Counter
    pub n = 0
    fn add(delta)
        this.n = this.n + delta
        return this.n
    fn fail()
        this.n = this.n + 1
        throw ValueError("after update")
class Inner
    pub counter = Counter()
class Outer
    pub inner = Inner()

box = Outer()
copy = box.inner.counter
alias = ref box
print(alias.inner.counter.add(box.inner.counter.add(1) + 1), copy.n)
try { box.inner.counter.fail() }
catch e: ValueError { print(box.inner.counter.n, alias.inner.counter.n) }
