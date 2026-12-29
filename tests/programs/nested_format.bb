# out: true true
x = []
for i in 0..200 { x = [x] }
result = string(x)
print(len(result) == 261, result[128] == "[")
