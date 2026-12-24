N = 5000
flags = []
for i in 0..N + 1
    append(flags, 1)
i = 2
while i * i <= N
    if flags[i] == 1
        j = i * i
        while j <= N
            flags[j] = 0
            j = j + i
    i = i + 1
count = 0
for i in 2..N + 1
    if flags[i] == 1 { count = count + 1 }
print(count)
