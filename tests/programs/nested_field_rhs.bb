# out: 7 1
class Pair
    pub x = 0
    pub y = 0
    fn next()
        this.y = this.y + 1
        return 7
class Box
    pub p = Pair()
b = Box()
b.p.x = b.p.next()
print(b.p.x, b.p.y)
