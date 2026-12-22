local N = tonumber(arg and arg[1]) or 5000
local flags = {}
for i = 0, N do
    flags[i] = 1
end
local i = 2
while i * i <= N do
    if flags[i] == 1 then
        local j = i * i
        while j <= N do
            flags[j] = 0
            j = j + i
        end
    end
    i = i + 1
end
local count = 0
for k = 2, N do
    if flags[k] == 1 then
        count = count + 1
    end
end
print(string.format("%d", count))
