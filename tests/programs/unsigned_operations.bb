# out: 20 b 66
# out: -1 0 -9223372036854775808
# out: true true true true
# out: true true false true
# out: 9
i = Uint32(1)
print([10, 20][i], "abc"[i], bytes("ABC")[i])
print(-i, -Uint64(0), -Uint64("9223372036854775808"))
print(-1 < i, i > -1, -1 != i, i == 1)
print(9007199254740993 > 9007199254740992.0, 0.5 < i, 2.0 < 1, 3 < 3.5)
nums = [5, 6]
nums[i] = 9
print(nums[1])
