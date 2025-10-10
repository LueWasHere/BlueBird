class C
    fn &init(n) { this.n = n }
    fn speak  { print(f"n={this.n}") }
    fn ping   { print("static-like") }  # no this usage

C.ping()            # ok: no instance required
obj = C(5)
obj.speak()         # ok: is instance
C.speak()           # PANIC!!, non-static method invoked