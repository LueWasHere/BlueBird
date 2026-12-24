# out: 4 255 true
# out: 0
# out: 255
# out: 65
# out: 66
# out: 0 0 true
source = [0, 255]
data: bytes = bytes(source) + bytes("AB")
source[0] = 7
copy = list(data)
copy[0] = 9
print(len(data), data[1], bytes(string(data)) == data)
for octet in data
    print(octet)
print(data[0], len(bytes([])), bytes("A") != bytes("B"))
