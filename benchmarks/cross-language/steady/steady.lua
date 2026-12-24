-- Shared in-process steady-state wrapper for Lua 5.4 and LuaJIT.
-- Usage: lua steady.lua workload.lua SIZE WARMUP REPS BATCH
local script = arg[1]
local size = arg[2]
local warmup = tonumber(arg[3])
local reps = tonumber(arg[4])
local batch = tonumber(arg[5])

local chunk, load_err = loadfile(script)
if not chunk then
    io.stderr:write(tostring(load_err) .. "\n")
    os.exit(2)
end

local real_print = print
local captured = ""

local function invoke()
    local call_arg = { [1] = size }
    arg = call_arg
    captured = ""
    print = function(...)
        local n = select("#", ...)
        local parts = {}
        for i = 1, n do
            parts[i] = tostring(select(i, ...))
        end
        captured = table.concat(parts, "\t")
    end
    local ok, err = pcall(chunk)
    if not ok then
        error(err)
    end
end

local function now_ns()
    return math.floor(os.clock() * 1000000000 + 0.5)
end

for _ = 1, warmup do
    local t0 = now_ns()
    for _ = 1, batch do
        invoke()
    end
    local t1 = now_ns()
    io.stderr:write(string.format("BENCH_WARMUP_NS %d\n", t1 - t0))
end

for _ = 1, reps do
    local t0 = now_ns()
    for _ = 1, batch do
        invoke()
    end
    local t1 = now_ns()
    io.stderr:write(string.format("BENCH_REP_NS %d\n", t1 - t0))
end

print = real_print
real_print(captured)
