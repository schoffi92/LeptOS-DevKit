-- lua --test's part, for run_host_tests.sh.
local test = require "test"
dofile(arg[1])
local bad = 0
for _, c in ipairs(test.cases) do
    local t = os.time()
    local ok, e = xpcall(c[2], debug.traceback)
    print((ok and "PASS " or "FAIL ") .. c[1] .. (os.time() - t > 4 and (" (%d s)"):format(os.time() - t) or "") .. (ok and "" or "\n    " .. tostring(e)))
    if not ok then bad = bad + 1 end
end
os.exit(bad == 0 and 0 or 1, true)
