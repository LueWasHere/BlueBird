class Point
    init(x, y) { this.x = x; this.y = y }
N = 200000
total = 0
for i in 0..N
    p = Point(i, i + 1)
    total = total + p.x + p.y
print(total)
