fn make(value)
    local: int32 = value
    return ref local

x = make(3)
y = make(8)
z = ref x
for i in 0..5000
    temp = make(i)
@z = 11
print(x, y, make(9) + 1)
outer = 0
if true {
    inner = "alive"
    outer = ref inner
}
print(outer)
