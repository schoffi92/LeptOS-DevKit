// cxxtest.cpp - libc++ on LeptOS: one program that touches most of the
// library and prints "cxxtest: N passed, M failed". Run it on LeptOS:
//   leptos-c++ -O2 -o cxxtest test/cxxtest.cpp
#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <future>
#include <iomanip>
#include <iostream>
#include <locale>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <typeinfo>
#include <unordered_map>
#include <variant>
#include <vector>

// The 16 KiB default stack is small for iostreams and regex.
extern "C" const size_t posix_stack_size = 1024 * 1024;

static int passed, failed;
static void check(bool ok, const char *what)
{
    if (ok)
        passed++;
    else {
        failed++;
        std::printf("FAIL: %s\n", what);
    }
}

// Static initialisation: constructors must have run before main.
struct Early {
    std::string s;
    Early() : s("constructed") {}
};
static Early early;

static thread_local int tls_counter = 0;

struct Base { virtual ~Base() = default; };
struct Derived : Base {};

static int thrower(int n)
{
    if (n > 3)
        throw std::runtime_error("deep " + std::to_string(n));
    return thrower(n + 1) + 1;      // frames to unwind through
}

int main()
{
    check(early.s == "constructed", "static constructors ran");

    // Exceptions: thrown from deep frames, a standard type, a type of ours,
    // rethrown, through a destructor, and std::exception_ptr.
    try { thrower(0); check(false, "no exception"); }
    catch (const std::runtime_error &e) { check(std::string(e.what()) == "deep 4", "runtime_error caught"); }
    try { throw 42; } catch (int n) { check(n == 42, "int thrown"); }
    try {
        try { throw std::out_of_range("x"); }
        catch (...) { throw; }
    } catch (const std::logic_error &) { check(true, "rethrow, caught as a base"); }
    {
        bool destroyed = false;
        struct Guard { bool &d; ~Guard() { d = true; } };
        try { Guard g{destroyed}; throw std::bad_alloc(); } catch (std::bad_alloc &) {}
        check(destroyed, "a destructor ran while unwinding");
    }
    {
        std::exception_ptr p;
        try { throw std::invalid_argument("kept"); } catch (...) { p = std::current_exception(); }
        try { std::rethrow_exception(p); }
        catch (const std::invalid_argument &e) { check(std::string(e.what()) == "kept", "exception_ptr"); }
    }
    try { std::vector<int>().at(3); check(false, "at() did not throw"); }
    catch (const std::out_of_range &) { check(true, "vector::at throws"); }

    // RTTI.
    {
        std::unique_ptr<Base> b(new Derived);
        check(dynamic_cast<Derived *>(b.get()) != nullptr, "dynamic_cast");
        check(typeid(*b) == typeid(Derived), "typeid");
    }

    // Strings, streams, formatting.
    {
        std::ostringstream os;
        os << std::setw(6) << std::setfill('0') << 42 << ' ' << std::fixed << std::setprecision(3) << 3.14159
           << ' ' << std::hex << 255;
        check(os.str() == "000042 3.142 ff", "ostringstream");
        std::istringstream is("12 3.5 word");
        int i; double d; std::string w;
        is >> i >> d >> w;
        check(i == 12 && d == 3.5 && w == "word", "istringstream");
        check(std::stoi("-17") == -17 && std::stod("2.5e3") == 2500.0, "stoi, stod");
        char buf[32];
        auto r = std::to_chars(buf, buf + sizeof buf, 123456789);
        check(std::string_view(buf, r.ptr - buf) == "123456789", "to_chars");
        int v = 0;
        std::from_chars(buf, r.ptr, v);
        check(v == 123456789, "from_chars");
        std::cout << "cxxtest: cout works, " << early.s << std::endl;
    }

    // Containers and algorithms.
    {
        std::vector<int> v{5, 3, 9, 1, 7};
        std::sort(v.begin(), v.end());
        check(v == std::vector<int>({1, 3, 5, 7, 9}), "sort");
        std::map<std::string, int> m{{"b", 2}, {"a", 1}};
        check(m.begin()->first == "a", "map");
        std::unordered_map<std::string, int> u;
        for (int k = 0; k < 1000; k++)
            u[std::to_string(k)] = k;
        check(u.size() == 1000 && u["999"] == 999, "unordered_map");
        std::variant<int, std::string> var = std::string("s");
        check(std::holds_alternative<std::string>(var), "variant");
        std::optional<int> o;
        check(!o && o.value_or(4) == 4, "optional");
        std::function<int(int)> f = [](int x) { return x * 2; };
        check(f(21) == 42, "function");
        auto sp = std::make_shared<int>(7);
        std::weak_ptr<int> wp = sp;
        check(*wp.lock() == 7 && sp.use_count() == 1, "shared_ptr");
    }

    // Threads, mutexes, condition variables, thread_local, futures, atomics.
    {
        std::mutex mu;
        std::condition_variable cv;
        int counter = 0;
        bool ready = false;
        std::vector<std::thread> ts;
        for (int t = 0; t < 4; t++)
            ts.emplace_back([&] {
                for (int k = 0; k < 1000; k++) {
                    tls_counter++;
                    std::lock_guard<std::mutex> lk(mu);
                    counter++;
                }
                check(tls_counter == 1000, "thread_local is per thread");
            });
        for (auto &t : ts)
            t.join();
        check(counter == 4000 && tls_counter == 0, "threads and a mutex");
        std::thread waker([&] {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            { std::lock_guard<std::mutex> lk(mu); ready = true; }
            cv.notify_one();
        });
        {
            std::unique_lock<std::mutex> lk(mu);
            check(cv.wait_for(lk, std::chrono::seconds(5), [&] { return ready; }), "condition_variable");
        }
        waker.join();
        auto fut = std::async(std::launch::async, [] { return 6 * 7; });
        check(fut.get() == 42, "async and future");
        std::promise<int> pr;
        auto pf = pr.get_future();
        std::thread([&] { try { throw std::domain_error("in thread"); } catch (...) { pr.set_exception(std::current_exception()); } }).join();
        try { pf.get(); check(false, "future exception"); }
        catch (const std::domain_error &) { check(true, "an exception across threads"); }
        std::atomic<int> a{0};
        std::thread aw([&] { std::this_thread::sleep_for(std::chrono::milliseconds(10)); a.store(1); a.notify_one(); });
        a.wait(0);
        check(a.load() == 1, "atomic wait and notify");
        aw.join();
    }

    // Time.
    {
        auto t0 = std::chrono::steady_clock::now();
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        check(ms >= 15 && ms < 2000, "steady_clock and sleep_for");
        check(std::chrono::system_clock::now().time_since_epoch().count() > 0, "system_clock");
    }

    // Random, regex, locale.
    {
        std::mt19937 gen(12345);
        std::uniform_int_distribution<int> dist(1, 6);
        int n = dist(gen);
        check(n >= 1 && n <= 6, "mt19937");
        std::random_device rd;
        (void)rd();
        check(true, "random_device");
        std::regex re(R"((\w+)@(\w+)\.org)");
        std::smatch m;
        std::string s = "mail jack@example.org now";
        check(std::regex_search(s, m, re) && m[1] == "jack" && m[2] == "example", "regex");
        check(std::regex_replace(std::string("a1b22c"), std::regex("[0-9]+"), "#") == "a#b#c", "regex_replace");
        std::locale c = std::locale::classic();
        check(std::toupper('q', c) == 'Q' && std::isdigit('7', c), "locale classic");
        check(std::use_facet<std::numpunct<char>>(c).decimal_point() == '.', "numpunct");
    }

    // Files: fstream and filesystem, in a scratch folder.
    {
        namespace fs = std::filesystem;
        std::error_code ec;
        fs::path dir = fs::temp_directory_path(ec) / "cxxtest";
        if (ec)
            dir = "cxxtest.dir";
        fs::remove_all(dir, ec);
        check(fs::create_directories(dir / "sub", ec) && !ec, "create_directories");
        {
            std::ofstream out(dir / "a.txt");
            out << "line one\nline two\n";
        }
        std::ifstream in(dir / "a.txt");
        std::string first;
        std::getline(in, first);
        check(first == "line one", "fstream");
        check(fs::file_size(dir / "a.txt", ec) == 18, "file_size");
        fs::rename(dir / "a.txt", dir / "sub" / "b.txt", ec);
        check(!ec && fs::exists(dir / "sub" / "b.txt"), "rename");
        int entries = 0;
        for (auto &e : fs::recursive_directory_iterator(dir, ec)) { (void)e; entries++; }
        check(entries == 2, "recursive_directory_iterator");
        check(fs::remove_all(dir, ec) == 3 && !ec, "remove_all");
        try { fs::file_size(dir / "gone"); check(false, "filesystem_error"); }
        catch (const fs::filesystem_error &) { check(true, "filesystem_error thrown"); }
    }

    std::printf("cxxtest: %d passed, %d failed\n", passed, failed);
    return failed != 0;
}
