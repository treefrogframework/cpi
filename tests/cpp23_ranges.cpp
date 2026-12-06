// C++23 ranges: ranges::to, views::enumerate, chunk, slide,
// cartesian_product, ranges::fold_left and formatting of ranges.
// Each check prints OK or NG; the exit status is 1 if any is NG.
#include <version>
#ifndef __cpp_lib_ranges_to_container
#error "std::ranges::to is not supported"
#endif
#ifndef __cpp_lib_ranges_enumerate
#error "std::views::enumerate is not supported"
#endif
#ifndef __cpp_lib_ranges_chunk
#error "std::views::chunk is not supported"
#endif
#ifndef __cpp_lib_ranges_slide
#error "std::views::slide is not supported"
#endif
#ifndef __cpp_lib_ranges_cartesian_product
#error "std::views::cartesian_product is not supported"
#endif
#ifndef __cpp_lib_ranges_fold
#error "std::ranges::fold_left is not supported"
#endif
#ifndef __cpp_lib_format_ranges
#error "formatting of ranges is not supported"
#endif
#ifndef __cpp_lib_print
#error "std::print is not supported"
#endif

#include <algorithm>
#include <format>
#include <functional>
#include <map>
#include <print>
#include <ranges>
#include <string>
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

int main()
{
    // ranges::to
    auto squares = std::views::iota(1, 6)
        | std::views::transform([](int x) { return x * x; })
        | std::ranges::to<std::vector>();
    std::println("squares = {}", squares);
    check("ranges::to", squares == std::vector {1, 4, 9, 16, 25});

    // views::enumerate
    std::vector<std::string> fruits {"apple", "banana", "cherry"};
    std::string listed;
    for (auto [i, name] : std::views::enumerate(fruits)) {
        listed += std::format("{}:{} ", i, name);
    }
    std::println("enumerate: {}", listed);
    check("views::enumerate", listed == "0:apple 1:banana 2:cherry ");

    // views::chunk and views::slide
    std::vector<int> nums {1, 2, 3, 4, 5};
    auto chunks = nums | std::views::chunk(2) | std::ranges::to<std::vector<std::vector<int>>>();
    auto windows = nums | std::views::slide(3) | std::ranges::to<std::vector<std::vector<int>>>();
    std::println("chunk(2) = {}, slide(3) = {}", chunks, windows);
    check("views::chunk", chunks.size() == 3 && chunks[2] == std::vector {5});
    check("views::slide", windows.size() == 3 && windows[1] == std::vector {2, 3, 4});

    // views::cartesian_product
    std::vector<char> letters {'a', 'b'};
    std::vector<int> digits {1, 2};
    std::string pairs;
    for (auto [l, d] : std::views::cartesian_product(letters, digits)) {
        pairs += std::format("{}{} ", l, d);
    }
    std::println("cartesian_product: {}", pairs);
    check("views::cartesian_product", pairs == "a1 a2 b1 b2 ");

    // ranges::fold_left
    int sum = std::ranges::fold_left(nums, 0, std::plus {});
    check("ranges::fold_left", sum == 15);

    // Formatting of ranges and maps
    std::map<std::string, int> ages {{"bob", 25}, {"alice", 30}};
    std::string text = std::format("{} {}", nums, ages);
    std::println("format: {}", text);
    check("format ranges", text == R"([1, 2, 3, 4, 5] {"alice": 30, "bob": 25})");

    return failures ? 1 : 0;
}
