local N = tonumber(arg and arg[1]) or 300000
local total = 0
for i = 0, N - 1 do
    local t = { i, i + 1, i + 2, i + 3 }
    total = total + t[1] + t[4]
end
print(string.format("%d", total))
