// modern.cpp - what leptos-clang++ adds over leptos-c++ (g++ 9, libc++ 12):
// C++20 and C++23, language and library. Prints a line per check and how
// many passed; exits 0 when all did.
//
//   leptos-clang++ -O2 -std=c++23 -o modern ports/clang/test/modern.cpp
//   (on LeptOS) modern
//
// It also builds and runs on Linux (clang++ -std=c++23 -stdlib=libc++),
// to compare.
#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <concepts>
#include <coroutine>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <format>
#include <map>
#include <mdspan>
#include <numbers>
#include <optional>
#include <print>
#include <ranges>
#include <source_location>
#include <span>
#include <sstream>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <variant>
#include <vector>

#if defined(__LeptOS__)
// LeptOS starts a program on 16 KiB of stack unless it asks for more.
extern "C" const std::size_t posix_stack_size = 1024 * 1024;
#endif

static int passed, failed;

static void check(bool ok, std::string_view what,
                  std::source_location where = std::source_location::current()) {
  if (ok) {
    ++passed;
    std::println("ok    {}", what);
  } else {
    ++failed;
    std::println("FAIL  {} (line {})", what, where.line());
  }
}

// ---- coroutines: a generator ------------------------------------------------
template <class T>
struct Gen {
  struct promise_type {
    T value{};
    Gen get_return_object() { return Gen{std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_always initial_suspend() noexcept { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    std::suspend_always yield_value(T v) noexcept { value = v; return {}; }
    void return_void() noexcept {}
    void unhandled_exception() { throw; }
  };
  std::coroutine_handle<promise_type> h;
  explicit Gen(std::coroutine_handle<promise_type> h) : h(h) {}
  Gen(Gen&& o) noexcept : h(std::exchange(o.h, {})) {}
  ~Gen() { if (h) h.destroy(); }
  bool next() { h.resume(); return !h.done(); }
  T value() const { return h.promise().value; }
};

static Gen<int> fibonacci(int n) {
  int a = 0, b = 1;
  for (int i = 0; i < n; ++i) {
    co_yield a;
    a = std::exchange(b, a + b);
  }
}

// ---- concepts ---------------------------------------------------------------
template <class T>
concept Shape = requires(const T& s) {
  { s.area() } -> std::convertible_to<double>;
};
struct Square { double side; double area() const { return side * side; } };
struct Circle { double r; double area() const { return std::numbers::pi * r * r; } };

static double total_area(const std::vector<std::variant<Square, Circle>>& shapes) {
  double sum = 0;
  for (const auto& s : shapes)
    sum += std::visit([](const Shape auto& x) { return x.area(); }, s);
  return sum;
}

// ---- std::expected ---------------------------------------------------------
static std::expected<int, std::string> parse_int(std::string_view s) {
  int v = 0;
  if (s.empty())
    return std::unexpected("empty");
  for (char c : s) {
    if (c < '0' || c > '9')
      return std::unexpected(std::format("bad digit '{}'", c));
    v = v * 10 + (c - '0');
  }
  return v;
}

// ---- consteval, constexpr containers ----------------------------------------
consteval int square(int x) { return x * x; }
constexpr int sum_of_squares(int n) {
  std::vector<int> v;
  for (int i = 1; i <= n; ++i) v.push_back(i * i);
  int s = 0;
  for (int x : v) s += x;
  return s;
}

int main() {
  std::println("C++ {} with libc++ {}, clang {}.{}", __cplusplus, _LIBCPP_VERSION,
               __clang_major__, __clang_minor__);

  // <format>, <print>
  check(std::format("{:>6}|{:<4}|{:^7}|", 42, "ab", 3.5) == "    42|ab  |  3.5  |", "format: width and alignment");
  check(std::format("{:#x} {:o} {:b} {:+}", 255, 8, 5, 7) == "0xff 10 101 +7", "format: bases and sign");
  check(std::format("{:.3f} {:e}", std::numbers::pi, 1234.5) == "3.142 1.234500e+03", "format: floating point");
  check(std::format("{}", std::vector{1, 2, 3}) == "[1, 2, 3]", "format: ranges (C++23)");
  check(std::format("{}", std::map<std::string, int>{{"a", 1}}) == "{\"a\": 1}", "format: maps (C++23)");

  // <ranges>
  auto evens_squared = std::views::iota(1, 11)
                     | std::views::filter([](int x) { return x % 2 == 0; })
                     | std::views::transform([](int x) { return x * x; });
  check(std::ranges::fold_left(evens_squared, 0, std::plus{}) == 220, "ranges: iota | filter | transform, fold_left");
  std::vector<std::string> words{"delta", "alpha", "charlie", "bravo"};
  std::ranges::sort(words);
  check(words.front() == "alpha" && words.back() == "delta", "ranges::sort");
  auto joined = words | std::views::join_with(std::string_view{","}) | std::ranges::to<std::string>();
  check(joined == "alpha,bravo,charlie,delta", "views::join_with, ranges::to (C++23)");
  int n = 0;
  for (auto [i, w] : std::views::enumerate(words))
    n += static_cast<int>(i) * static_cast<int>(w.size());
  check(n == 5 * 1 + 7 * 2 + 5 * 3, "views::enumerate (C++23)");
  auto pairs = std::views::zip(std::views::iota(0), words) | std::ranges::to<std::vector>();
  check(pairs.size() == 4 && std::get<1>(pairs[2]) == "charlie", "views::zip (C++23)");
  auto runs = std::vector{1, 2, 3, 2, 4, 5, 1} | std::views::chunk_by(std::ranges::less{})
            | std::ranges::to<std::vector<std::vector<int>>>();
  check(runs.size() == 3 && runs[1] == std::vector{2, 4, 5}, "views::chunk_by (C++23)");

  // coroutines
  std::vector<int> fib;
  for (auto g = fibonacci(10); g.next();)
    fib.push_back(g.value());
  check(fib == std::vector{0, 1, 1, 2, 3, 5, 8, 13, 21, 34}, "coroutines: a generator");

  // concepts, variant
  check(total_area({Square{2}, Circle{1}, Square{1}}) > 8.14 && total_area({Square{2}}) == 4,
        "concepts and abbreviated templates");

  // expected
  check(parse_int("1234").value() == 1234, "expected: a value");
  check(parse_int("12x").error() == "bad digit 'x'", "expected: an error");
  check(parse_int("7").transform([](int v) { return v * 6; }).value_or(0) == 42, "expected: transform");

  // consteval, constexpr vector
  static_assert(square(12) == 144);
  static_assert(sum_of_squares(4) == 30);
  check(true, "consteval, constexpr std::vector");

  // <bit>, <span>, <mdspan>
  check(std::popcount(0xF0F0u) == 8 && std::bit_width(1000u) == 10 && std::has_single_bit(64u), "<bit>");
  check(std::byteswap(std::uint32_t{0x11223344}) == 0x44332211, "byteswap (C++23)");
  int grid[6] = {1, 2, 3, 4, 5, 6};
  std::span<int> sp(grid);
  check(sp.subspan(2, 3)[0] == 3 && sp.last(1)[0] == 6, "<span>");
  std::mdspan m(grid, 2, 3);
  check(m[1, 2] == 6 && m.extent(0) == 2, "mdspan, multidimensional [] (C++23)");

  // threads: jthread, stop_token, atomic wait, latch-like counting
  std::atomic<int> ticks{0};
  {
    std::jthread worker([&](std::stop_token st) {
      while (!st.stop_requested()) {
        ticks.fetch_add(1);
        ticks.notify_all();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
    });
    int seen = ticks.load();
    while (seen < 3) {
      ticks.wait(seen);
      seen = ticks.load();
    }
  }  // the jthread asks the worker to stop and joins it
  check(ticks.load() >= 3, "jthread, stop_token, atomic::wait");

  // chrono calendar (no time zone database on LeptOS)
  using namespace std::chrono;
  constexpr year_month_day d = 2026y / December / 23d;
  check(weekday{sys_days{d}} == Wednesday, "chrono calendar: 2026-12-23 is a Wednesday");
  check(std::format("{:%Y-%m-%d}", sys_days{d}) == "2026-12-23", "chrono formatting");

  // exceptions still work across the new library
  bool caught = false;
  try {
    (void) std::vformat("{:d}", std::make_format_args(words.front()));  // a string as an integer
  } catch (const std::format_error&) {
    caught = true;
  }
  check(caught, "format_error thrown and caught");

  // string additions
  std::string s = "hello, world";
  check(s.starts_with("hello") && s.ends_with("world") && s.contains(", "), "string starts_with, contains (C++23)");

  std::println("{} passed, {} failed", passed, failed);
  return failed == 0 ? 0 : 1;
}
