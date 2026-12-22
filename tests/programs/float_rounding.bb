# out: 16777216 16777217
# out: -3 3 0.125
x: float32 = 16777217.0
y: float64 = 16777217.0
print(int64(x), int64(y))
print(int32(-3.75), int32(3.75), 1.25e-1)
