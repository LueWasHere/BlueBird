local REPS = tonumber(arg and arg[1]) or 20000
local total = 0
for _ = 1, REPS do
    local a = 0
    local b = 1
    for _ = 1, 47 do
        local nextv = a + b
        a = b
        b = nextv
    end
    total = (total + a) % 1000000007
end
print(string.format("%d", total))
