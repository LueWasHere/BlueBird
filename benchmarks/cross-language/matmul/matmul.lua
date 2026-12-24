local N = tonumber(arg and arg[1]) or 48
local a = {}
local b = {}
local c = {}
for i = 0, N - 1 do
    for j = 0, N - 1 do
        local idx = i * N + j + 1
        a[idx] = (i * 3 + j * 5 + 1) % 17
        b[idx] = (i * 7 + j * 11 + 2) % 13
    end
end
for i = 0, N - 1 do
    for j = 0, N - 1 do
        local s = 0
        for k = 0, N - 1 do
            s = s + a[i * N + k + 1] * b[k * N + j + 1]
        end
        c[i * N + j + 1] = s
    end
end
local total = 0
for idx = 1, N * N do
    total = (total * 131 + c[idx]) % 1000000007
end
print(string.format("%d", total))
