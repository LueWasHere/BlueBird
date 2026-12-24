N = 200000
x: float64 = 1.0
sum: float64 = 0.0
i = 0
while i < N
    x = (x * 1.000001 + 0.5) / 1.000001
    sum = sum + x / float64(i + 1)
    i = i + 1
print(int64(sum * 1000.0))
