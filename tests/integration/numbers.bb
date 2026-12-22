a: int8 = -128
b: int16 = 32767
c: Uint16 = 65535
d: Uint64 = 9223372036854775807
print(a, b, c, d * 2 + 1)
print(-9223372036854775808, int32("42"), int64(3.75), bool(0))
x: float32 = 1.5
y: Ufloat64 = float64(4)
print(x / y, -2.0e2, string(Uint64("18446744073709551615")))
