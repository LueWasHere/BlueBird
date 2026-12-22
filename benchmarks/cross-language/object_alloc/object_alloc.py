import sys
class Point:
    __slots__ = ("x", "y")
    def __init__(self, x, y):
        self.x = x
        self.y = y
N = int(sys.argv[1]) if len(sys.argv) > 1 else 200000
total = 0
for i in range(N):
    p = Point(i, i + 1)
    total = total + p.x + p.y
print(total)
