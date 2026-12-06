// C++23 library utilities: monadic operations of std::expected and
// std::optional, std::move_only_function, string::contains,
// std::to_underlying, std::byteswap.
// Each check prints OK or NG; the exit status is 1 if any is NG.
#include <version>
#if !defined(__cpp_lib_expected) || __cpp_lib_expected < 202211
#error "monadic operations of std::expected are not supported"
#endif
#if !defined(__cpp_lib_optional) || __cpp_lib_optional < 202110
#error "monadic operations of std::optional are not supported"
#endif
#ifndef __cpp_lib_move_only_function
#error "std::move_only_function is not supported"
#endif
#ifndef __cpp_lib_string_contains
#error "std::string::contains is not supported"
#endif
#ifndef __cpp_lib_to_underlying
#error "std::to_underlying is not supported"
#endif
#ifndef __cpp_lib_byteswap
#error "std::byteswap is not supported"
#endif
#ifndef __cpp_lib_print
#error "std::print is not supported"
#endif

#include <bit>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <print>
#include <string>
#include <string_view>
#include <utility>

static int failures = 0;

static void check(std::string_view name, bool ok)
{
    std::println("{}: {}", ok ? "OK" : "NG", name);
    if (!ok) {
        failures++;
    }
}

static std::expected<int, std::string> parse(std::string_view s)
{
    if (s.empty() || s.find_first_not_of("0123456789") != std::string_view::npos) {
        return std::unexpected(std::string("not a number: ") + std::string(s));
    }
    return std::stoi(std::string(s));
}

static std::expected<int, std::string> half(int n)
{
    if (n % 2) {
        return std::unexpected(std::string("odd"));
    }
    return n / 2;
}

enum class Color : std::uint8_t { Red = 1, Green = 2, Blue = 4 };

int main()
{
    // std::expected: and_then, transform, or_else
    auto ok = parse("42").and_then(half).transform([](int n) { return n + 1; });
    auto odd = parse("7").and_then(half);
    auto bad = parse("x1").or_else([](const std::string &) -> std::expected<int, std::string> { return 0; });
    std::println("expected: {} / {} / {}", *ok, odd.error(), *bad);
    check("expected::and_then / transform", ok && *ok == 22);
    check("expected error", !odd && odd.error() == "odd");
    check("expected::or_else", bad && *bad == 0);

    // std::optional: transform, and_then, or_else
    std::optional<int> some = 4;
    std::optional<int> none;
    auto doubled = some.transform([](int x) { return x * 2; });
    auto fallback = none.or_else([] { return std::optional<int>(-1); });
    check("optional::transform", doubled == 8);
    check("optional::or_else", fallback == -1);

    // std::move_only_function: holds a move-only lambda
    auto ptr = std::make_unique<int>(10);
    std::move_only_function<int(int)> add = [p = std::move(ptr)](int x) { return *p + x; };
    check("move_only_function", add(5) == 15);

    // string::contains, std::to_underlying, std::byteswap
    std::string text = "Hello, C++23";
    check("string::contains", text.contains("C++") && !text.contains("Java"));
    check("to_underlying", std::to_underlying(Color::Blue) == 4);
    check("byteswap", std::byteswap(std::uint32_t {0x12345678}) == 0x78563412);

    return failures ? 1 : 0;
}
