# out: [6, 0, 15]
totals = []
for row in [[1, 2, 3], [], [4, 5, 6]]
    sum = 0
    for number in row { sum = sum + number }
    append(totals, sum)
print(totals)
