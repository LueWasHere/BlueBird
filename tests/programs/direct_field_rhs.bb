# out: 7 1
class Pair
    pub x = 0
    pub y = 0
    fn next()
        this.y = this.y + 1
        return 7
p = Pair()
p.x = p.next()
print(p.x, p.y)
