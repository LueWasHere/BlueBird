local N = tonumber(arg and arg[1]) or 200000
local x = 1.0
local total = 0.0
for i = 0, N - 1 do
    x = (x * 1.000001 + 0.5) / 1.000001
    total = total + x / (i + 1)
end
print(string.format("%d", math.floor(total * 1000)))
