// unwind_host.cpp - test the LeptOS libunwind change (dl_iterate_phdr from
// the program's own headers) on Linux: libunwind built with -D__LeptOS__,
// linked in a non-PIE program laid out as LeptOS's are, so that its
// _Unwind_RaiseException does every throw (run_unwind_test.sh).
#include <cstdio>
#include <stdexcept>
#include <string>
#include <thread>
#include <unwind.h>

static int passed, failed;
static void check(bool ok, const char *what)
{
    if (ok) passed++;
    else { failed++; std::printf("FAIL: %s\n", what); }
}

__attribute__((noinline)) static int deep(int n)
{
    if (n == 0)
        throw std::runtime_error("bottom");
    return deep(n - 1) + 1;
}

static _Unwind_Reason_Code count_frame(struct _Unwind_Context *, void *arg)
{
    ++*static_cast<int *>(arg);
    return _URC_NO_REASON;
}

__attribute__((noinline)) static int backtrace_depth(int n)
{
    if (n > 0)
        return backtrace_depth(n - 1) + 0;
    int frames = 0;
    _Unwind_Backtrace(count_frame, &frames);
    return frames;
}

int main()
{
    try { deep(20); check(false, "no exception"); }
    catch (const std::runtime_error &e) { check(std::string(e.what()) == "bottom", "throw through 20 frames"); }
    bool dtor = false;
    struct G { bool &d; ~G() { d = true; } };
    try { G g{dtor}; deep(3); } catch (...) {}
    check(dtor, "cleanup ran");
    int caught = 0;
    std::thread t([&] { try { deep(5); } catch (const std::exception &) { caught = 1; } });
    t.join();
    check(caught == 1, "throw in a thread");
    check(backtrace_depth(10) >= 12, "_Unwind_Backtrace walks the frames");
    std::printf("unwind_host: %d passed, %d failed\n", passed, failed);
    return failed != 0;
}
