-- test.lua - checks LuaJIT where it depends on the system: machine code
-- memory, the FFI and its callbacks, the profiler's thread, errors.
--
--   /apps/luajit/bin/luajit test.lua        (or a luajit on the PC)
--
-- A C module is tried as well if mod.so is here (leptos-cc -shared -o mod.so mod.c).
local ffi = require "ffi"
local util = require "jit.util"
local checks, failures = 0, 0
local function check(ok, what)
  checks = checks + 1
  if not ok then failures = failures + 1; print("FAIL " .. what) end
end

-- Traces made and given up, as the compiler reports them.
local made, aborted = 0, 0
jit.attach(function(what) if what == "stop" then made = made + 1 elseif what == "abort" then aborted = aborted + 1 end end, "trace")

check(jit.status() == true, "the JIT compiler is on")
check(jit.arch == "x64" and ffi.abi "64bit" and ffi.abi "gc64", "x64, GC64")

-- The same work compiled and interpreted.
local function work(n)
  local s, t = 0, {}
  for i = 1, n do
    t[i % 97 + 1] = (t[i % 97 + 1] or 0) + bit.bxor(i, 0x55) % 11
    s = s + math.sqrt(i) * (i % 3 == 0 and 1 or -0.5)
  end
  for i = 1, 97 do s = s + (t[i] or 0) end
  return s
end
local n = tonumber(arg and arg[1]) or 3000000
local before = made
local c0 = os.clock(); local a = work(n); local fast = os.clock() - c0
check(made > before, "the hot loop was compiled")
jit.off(work)
c0 = os.clock(); local b = work(n); local slow = os.clock() - c0
check(a == b, "compiled and interpreted agree")
print(("compiled %.3f s, interpreted %.3f s"):format(fast, slow))

-- Many functions: machine code areas filled, thrown away and filled again.
local sum, first = 0, made
for i = 1, 3000 do
  local f = loadstring(("local s = 0; for i = 1, 200 do s = s + i %% %d + %d end; return s"):format(i % 50 + 2, i))
  local g = loadstring(("local s = 0; for i = 1, 200 do s = s + i %% %d + %d end; return s"):format(i % 50 + 2, i))
  jit.off(g)
  if f() == g() then sum = sum + 1 end
end
check(sum == 3000, "3000 functions, compiled and interpreted, agree")
check(made - first > 2000, "and most were compiled: " .. made - first)

-- Errors through compiled code.
local function bad(i) if i == 5000 then error("five thousand") end return i end
local ok, msg = pcall(function() local s = 0; for i = 1, 6000 do s = s + bad(i) end end)
check(not ok and tostring(msg):find "five thousand", "an error out of a compiled loop")
local function deep(x) return 1 + deep(x + 1) end
ok, msg = pcall(deep, 1)
check(not ok and tostring(msg):find "stack overflow", "stack overflow is an error")
local co = coroutine.wrap(function() for i = 1, 1000 do coroutine.yield(i) end return "end" end)
local last; for i = 1, 1001 do last = co() end
check(last == "end", "coroutines")

-- The FFI: calls, structs, callbacks (machine code made for each).
ffi.cdef [[
size_t strlen(const char *s);
int snprintf(char *buf, size_t n, const char *fmt, ...);
void qsort(void *base, size_t n, size_t size, int (*cmp)(const int *a, const int *b));
void *mmap(void *addr, size_t len, int prot, int flags, int fd, long off);
typedef struct { double x, y; uint8_t tag; } point_t;
]]
local len = 0
for i = 1, 1000 do len = len + tonumber(ffi.C.strlen("LeptOS")) end
check(len == 6000, "ffi.C calls from a compiled loop")
local buf = ffi.new("char[64]")
ffi.C.snprintf(buf, 64, "%d %s %.2f", ffi.new("int", 42), "x", 1.5)
check(ffi.string(buf) == "42 x 1.50", "a variadic function")
local pts = ffi.new("point_t[1000]")
for i = 0, 999 do pts[i].x, pts[i].y, pts[i].tag = i, -i, i % 256 end
local px = 0; for i = 0, 999 do px = px + pts[i].x + pts[i].tag end
check(px == 499500 + 124716, "an array of structs")
local ints = ffi.new("int[500]"); for i = 0, 499 do ints[i] = (i * 7919) % 500 end
local cmp = ffi.cast("int (*)(const int *, const int *)", function(p, q) return p[0] - q[0] end)
jit.off(true, true)
ffi.C.qsort(ints, 500, 4, cmp)
jit.on(true, true)
cmp:free()
local sorted = true; for i = 0, 499 do sorted = sorted and ints[i] == i end
check(sorted, "qsort calls back into Lua")
check(ffi.cast("intptr_t", ffi.C.mmap(nil, 4096, 7, 0x22, -1, 0)) == -1 or jit.os ~= "POSIX",
      "the system gives nobody memory both writable and executable")
ok, msg = pcall(ffi.load, "z")
if ok then
  ffi.cdef "unsigned long crc32(unsigned long c, const char *b, unsigned n);"
  check(msg.crc32(0, "123456789", 9) == 0xcbf43926, "ffi.load of libz")
else
  print("no libz: " .. tostring(msg))
end

-- Memory: garbage and large tables.
collectgarbage()
for r = 1, 5 do
  local big = {}
  for i = 1, 200000 do big[i] = { i, tostring(i) } end
  if r == 5 then check(big[199999][2] == "199999", "large tables") end
end
collectgarbage(); collectgarbage()
check(collectgarbage "count" < 20000, "the memory is collected")

-- String buffers (they grow by the allocator's remap).
local sb = require("string.buffer").new()
for i = 1, 100000 do sb:put(i, ",") end
check(#sb == 588895, "a string buffer")
check(require("string.buffer").decode(require("string.buffer").encode({ a = { 1, 2.5, "x" } })).a[3] == "x", "serialized")

-- The profiler: a thread that looks every 5 ms.
local samples = 0
local prof = require "jit.profile"
prof.start("fi5", function(th, k) samples = samples + k end)
c0 = os.time(); repeat work(20000) until samples > 3 or os.time() - c0 > 20
prof.stop()
check(samples > 3, "the profiler sees the program run")

-- What the compiler wrote can be read back.
local dis = {}
jit.flush()
jit.on(work)
work(1000)
ok, msg = pcall(function()
  require("jit.dis_x64").disass(util.tracemc(1), 0, function(s) dis[#dis + 1] = s end)
end)
check(ok and #dis > 5, "the machine code read back: " .. tostring(msg))

local modok, mod = pcall(require, "mod")
if modok then check(mod.add(40, 2) == 42 and mod.map({ 1, 2, 3 }, function(x) return x * 2 end)[3] == 6, "a C module") end

print(("%d traces made, %d given up%s"):format(made, aborted, modok and "; with a C module" or ""))
if failures > 0 then print(failures .. " of " .. checks .. " checks FAILED"); os.exit(1) end
print("all " .. checks .. " LuaJIT checks passed")
