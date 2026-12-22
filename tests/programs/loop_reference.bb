# out: 1
# out: 2
# out: 3
for i in 0..3
    a = i
    r = ref a
    @r = i + 1
    print(a)
