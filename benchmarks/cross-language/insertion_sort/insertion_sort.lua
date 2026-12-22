local N = tonumber(arg and arg[1]) or 768
local xs = {}
for i = 0, N - 1 do
    xs[i + 1] = (i * 7919 + 12345) % 100000
end
for i = 2, N do
    local key = xs[i]
    local j = i
    while j > 1 and xs[j - 1] > key do
        xs[j] = xs[j - 1]
        j = j - 1
    end
    xs[j] = key
end
local total = 0
for i = 1, N do
    total = (total * 31 + xs[i]) % 1000000007
end
print(string.format("%d", total))
