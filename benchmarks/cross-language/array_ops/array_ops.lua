local ROUNDS = tonumber(arg and arg[1]) or 800
local n = 512
local base = {}
local filtered = {}
local rev = {}
for i = 0, n - 1 do
    base[i + 1] = (i * 7919 + 12345) % 100003
end
for i = 0, n - 1 do
    local v = base[i + 1]
    if v % 2 == 1 then
        filtered[#filtered + 1] = v
    end
    rev[i + 1] = base[n - i]
end
local total = 0
for _ = 1, ROUNDS do
    local s = 0
    for i = 1, #filtered do
        s = s + filtered[i]
    end
    for i = 1, n do
        s = s + rev[i]
    end
    total = (total + s) % 1000000007
end
print(string.format("%d", total))
