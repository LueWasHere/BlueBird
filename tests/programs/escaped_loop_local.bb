# out: 0
a = 0
r = ref a
for i in 0..3
    local = i
    if i == 0 { r = ref local }
print(r)
