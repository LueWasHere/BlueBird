local N = tonumber(arg and arg[1]) or 500000
local function add(a, b)
    return a + b
end
local total = 0
for i = 0, N - 1 do
    total = add(total, i % 13)
end
print(string.format("%d", total))
