local N = tonumber(arg and arg[1]) or 100000
local function mix(seed, n)
    local a = seed
    local b = seed + 1
    local c = seed + 2
    local d = seed + 3
    local e = seed + 4
    local f = seed + 5
    local g = seed + 6
    local h = seed + 7
    for _ = 1, n do
        a = (a * 3 + b) % 1000003
        b = (b * 5 + c) % 1000003
        c = (c * 7 + d) % 1000003
        d = (d * 11 + e) % 1000003
        e = (e * 13 + f) % 1000003
        f = (f * 17 + g) % 1000003
        g = (g * 19 + h) % 1000003
        h = (h * 23 + a) % 1000003
    end
    return (a + b + c + d + e + f + g + h) % 1000000007
end
print(string.format("%d", mix(12345, N)))
