local N = tonumber(arg and arg[1]) or 20000
local parts = {}
for i = 1, N do
    parts[i] = "12"
end
local s = table.concat(parts)
local total = 0
for i = 1, #s do
    total = total + string.byte(s, i) - 48
end
print(string.format("%d %d", #s, total))
