local N = tonumber(arg and arg[1]) or 600
local total = 0
for i = 0, N - 1 do
    for j = 0, N - 1 do
        total = total + (i * j) % 7
    end
end
print(string.format("%d", total))
