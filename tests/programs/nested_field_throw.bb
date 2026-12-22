# out: 0 1
class Pair
    pub x = 0
    pub y = 0
    fn fail()
        this.y = this.y + 1
        throw ValueError("stop")
class Box
    pub p = Pair()
class Outer
    pub b = Box()
o = Outer()
try { o.b.p.x = o.b.p.fail() }
catch e { print(o.b.p.x, o.b.p.y) }
