# error: private field
class Counter
    fn step { print("unexpected") }
class Box
    priv counter = Counter()
b = Box()
b.counter.step()
