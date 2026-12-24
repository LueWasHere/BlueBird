local N = tonumber(arg and arg[1]) or 4000
local best = 0
for start = 1, N - 1 do
    local x = start
    local steps = 0
    while x ~= 1 do
        if x % 2 == 0 then
            x = math.floor(x / 2)
        else
            x = 3 * x + 1
        end
        steps = steps + 1
    end
    if steps > best then
        best = steps
    end
end
print(string.format("%d", best))
