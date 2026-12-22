local N = tonumber(arg and arg[1]) or 500000
local x = 12345
local total = 0
for _ = 1, N do
    x = (x * 48271) % 2147483647
    total = (total + x) % 1000000007
end
print(string.format("%d", total))
