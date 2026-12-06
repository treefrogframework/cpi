// C++26 features supported only by the newest compilers: structured
// binding packs and std::inplace_vector.
// Each check prints OK or NG; the exit status is 1 if any is NG.
#include <version>
#if !defined(__cpp_structured_bindings) || __cpp_structured_bindings < 202411
#error "structured binding packs are not supported"
#endif
#ifndef __cpp_lib_inplace_vector
#error "std::inplace_vector is not supported"
#endif
#ifndef __cpp_lib_format_ranges
#error "formatting of ranges is not supported"
#endif
#ifndef __cpp_lib_print
#error "std::print is not supported"
#endif

#include <inplace_vector>
#include <print>
#include <string_view>

static int failures = 0;

static void check(std::string_view name, bool ok)
{
    std::println("{}: {}", ok ? "OK" : "NG", name);
    if (!ok) {
        failures++;
    }
}

struct Point3 {
    int x, y, z;
};

// Structured binding pack: the members of any aggregate as a pack
template <typename T>
constexpr int sumMembers(const T &t)
{
    auto [... members] = t;
    return (members + ...);
}

int main()
{
    check("structured binding pack", sumMembers(Point3 {1, 2, 3}) == 6);

    // std::inplace_vector: fixed capacity, no heap allocation
    std::inplace_vector<int, 4> v {1, 2, 3};
    v.push_back(4);
    auto *extra = v.try_push_back(5);  // full: returns nullptr
    std::println("inplace_vector = {}", v);
    check("inplace_vector", v.size() == 4 && v.capacity() == 4 && extra == nullptr);

    return failures ? 1 : 0;
}

// CompileOptions: -std=c++2c
