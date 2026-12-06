// C++23 std::generator: a coroutine that yields values lazily.
// Each check prints OK or NG; the exit status is 1 if any is NG.
#include <version>
#ifndef __cpp_lib_generator
#error "std::generator is not supported"
#endif
#ifndef __cpp_lib_format_ranges
#error "formatting of ranges is not supported"
#endif
#ifndef __cpp_lib_print
#error "std::print is not supported"
#endif

#include <generator>
#include <print>
#include <ranges>
#include <string_view>
#include <vector>

static int failures = 0;

static void check(std::string_view name, bool ok)
{
    std::println("{}: {}", ok ? "OK" : "NG", name);
    if (!ok) {
        failures++;
    }
}

// Infinite sequence of Fibonacci numbers
static std::generator<long long> fibonacci()
{
    long long a = 0, b = 1;
    while (true) {
        co_yield a;
        a = std::exchange(b, a + b);
    }
}

// Yields the elements of another generator (elements_of)
static std::generator<int> countdown(int n)
{
    if (n < 0) {
        co_return;
    }
    co_yield n;
    co_yield std::ranges::elements_of(countdown(n - 1));
}

int main()
{
    std::vector<long long> fib;
    for (auto x : fibonacci() | std::views::take(10)) {
        fib.push_back(x);
    }
    std::println("fibonacci = {}", fib);
    check("generator with views::take", fib == std::vector<long long> {0, 1, 1, 2, 3, 5, 8, 13, 21, 34});

    std::vector<int> down;
    for (int x : countdown(3)) {
        down.push_back(x);
    }
    std::println("countdown = {}", down);
    check("ranges::elements_of", down == std::vector {3, 2, 1, 0});

    return failures ? 1 : 0;
}
