# out: 1 9 1
class Point
    init(x) { this.x = x }
class Box
    init(p: Point) { this.point = p }
p = Point(1)
first = Box(p)
second = first
second.point.x = 9
print(first.point.x, second.point.x, p.x)
