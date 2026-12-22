local N = tonumber(arg and arg[1]) or 200000
local total = 0
for i = 0, N - 1 do
    local p = { x = i, y = i + 1 }
    total = total + p.x + p.y
end
print(string.format("%d", total))
