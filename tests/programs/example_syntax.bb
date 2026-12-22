# out: 2147483647 1 234 [1, 234]
# out: 5 6
# out: 18446744073709551614
# out: 7 8
# out: 255
###
Ignored words, punctuation and unmatched quotes: ' & ^
###
big = 2,147,483,647
a, b = 1,234
print(big, a, b, [1,234])
sum = 0
for (i: Uint64 in 0..4) { sum = sum + i }
print(5 if true else 1 / 0, sum if false else 6 if true else 0)
for i: Uint64 in 18446744073709551614..18446744073709551615
    print(i)
for (val: int32 in [7, 8]) {
    if val == 8 { print(7, val) }
}
for i: Uint8 in 255..256 { print(i) }
