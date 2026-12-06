// C++26 language features: pack indexing, the placeholder variable "_",
// "= delete" with a reason, structured binding as a condition, constexpr
// cast from void*, user-generated static_assert messages.
// Each check prints OK or NG; the exit status is 1 if any is NG.
#include <version>
#ifndef __cpp_pack_indexing
#error "pack indexing is not supported"
#endif
#ifndef __cpp_placeholder_variables
#error "placeholder variables (_) are not supported"
#endif
#ifndef __cpp_deleted_function
#error "= delete with a reason is not supported"
#endif
#if !defined(__cpp_constexpr) || __cpp_constexpr < 202306
#error "constexpr cast from void* is not supported"
#endif
#if !defined(__cpp_static_assert) || __cpp_static_assert < 202306
#error "user-generated static_assert messages are not supported"
#endif
#ifndef __cpp_lib_print
#error "std::print is not supported"
#endif

#include <print>
#include <string_view>
#include <tuple>
#include <type_traits>

static int failures = 0;

static void check(std::string_view name, bool ok)
{
    std::println("{}: {}", ok ? "OK" : "NG", name);
    if (!ok) {
        failures++;
    }
}

// Pack indexing
template <typename... Ts>
constexpr auto last(Ts... args)
{
    return args...[sizeof...(Ts) - 1];
}

template <typename... Ts>
using First = Ts...[0];

// = delete("reason")
int square(int x) { return x * x; }
int square(double) = delete("use the int version");

// Structured binding as a condition: tested after the binding
struct Result {
    int code;
    int value;
    explicit operator bool() const { return code == 0; }
};

// constexpr cast from void*
constexpr int throughVoidPointer()
{
    int x = 42;
    void *p = &x;
    return *static_cast<int *>(p);
}
static_assert(throughVoidPointer() == 42);

// static_assert with a message made by the program
struct Message {
    constexpr const char *data() const { return "generated message"; }
    constexpr int size() const { return 17; }
};
static_assert(sizeof(int) >= 2, Message {});

int main()
{
    check("pack indexing: value", last(1, 2.5, 'c') == 'c');
    check("pack indexing: type", std::is_same_v<First<long, int>, long>);

    // Placeholder "_": may be declared more than once
    auto _ = std::ignore;
    auto [x, _] = std::tuple {1, 2};
    check("placeholder _", x == 1);

    check("= delete(\"reason\")", square(3) == 9);

    int got = 0;
    if (auto [code, value] = Result {0, 7}) {
        got = value + code;
    }
    check("structured binding as a condition", got == 7);

    check("constexpr cast from void*", throughVoidPointer() == 42);
    check("static_assert with a generated message", true);

    return failures ? 1 : 0;
}

// CompileOptions: -std=c++2c
