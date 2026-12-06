// C++23 std::flat_map and std::flat_set: sorted containers on contiguous
// storage.
// Each check prints OK or NG; the exit status is 1 if any is NG.
#include <version>
#ifndef __cpp_lib_flat_map
#error "std::flat_map is not supported"
#endif
#ifndef __cpp_lib_flat_set
#error "std::flat_set is not supported"
#endif
#ifndef __cpp_lib_format_ranges
#error "formatting of ranges is not supported"
#endif
#ifndef __cpp_lib_print
#error "std::print is not supported"
#endif

#include <flat_map>
#include <flat_set>
#include <print>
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
    std::flat_map<std::string, int> stock;
    stock["pear"] = 3;
    stock["apple"] = 5;
    stock.insert({"melon", 1});
    stock["apple"] += 2;

    std::vector<std::string> keys(stock.keys().begin(), stock.keys().end());
    std::println("flat_map = {}", stock);
    check("flat_map: sorted keys", keys == std::vector<std::string> {"apple", "melon", "pear"});
    check("flat_map: lookup", stock.at("apple") == 7 && !stock.contains("grape"));

    std::flat_set<int> set {5, 1, 3, 1, 5};
    std::println("flat_set = {}", set);
    check("flat_set: unique and sorted", set.size() == 3 && *set.begin() == 1);

    return failures ? 1 : 0;
}
