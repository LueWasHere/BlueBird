# error: expected writable reference
class Base { pub a = 1 }
class Derived { init { super(Base) } }
fn change(b: ref Base) { b.a = 2 }
d: Derived = Derived()
change(ref d)
