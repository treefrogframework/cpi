// C++23 language features: deducing this, if consteval, auto(x),
// multidimensional subscript operator, static operator().
// Each check prints OK or NG; the exit status is 1 if any is NG.
#include <version>
#ifndef __cpp_explicit_this_parameter
#error "deducing this is not supported"
#endif
#ifndef __cpp_if_consteval
#error "if consteval is not supported"
#endif
#ifndef __cpp_auto_cast
#error "auto(x) is not supported"
#endif
#ifndef __cpp_multidimensional_subscript
#error "multidimensional operator[] is not supported"
#endif
#ifndef __cpp_static_call_operator
#error "static operator() is not supported"
#endif
#ifndef __cpp_lib_print
#error "std::print is not supported"
#endif

#include <print>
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

// Deducing this: one function for const and non-const objects
struct Counter {
    int value = 0;
    auto &&get(this auto &&self) { return self.value; }
    void add(this Counter &self, int n) { self.value += n; }
};

// if consteval: a different path at compile time and at run time
consteval int compileTimeValue() { return 1; }

constexpr int where()
{
    if consteval {
        return compileTimeValue();
    } else {
        return 2;
    }
}

// Multidimensional subscript operator
struct Matrix {
    int rows, cols;
    std::vector<int> data;
    Matrix(int r, int c) : rows(r), cols(c), data(r * c) {}
    int &operator[](int r, int c) { return data[r * cols + c]; }
};

// static operator()
struct Twice {
    static int operator()(int x) { return x * 2; }
};

int main()
{
    // Recursive lambda with deducing this
    auto fib = [](this auto self, int n) -> int {
        return n < 2 ? n : self(n - 1) + self(n - 2);
    };
    std::println("fib(10) = {}", fib(10));
    check("deducing this: recursive lambda", fib(10) == 55);

    Counter c;
    c.add(5);
    const Counter &cc = c;
    check("deducing this: member function", c.get() == 5 && cc.get() == 5);

    constexpr int ct = where();
    int rt = where();
    check("if consteval", ct == 1 && rt == 2);

    std::vector<int> v {1, 2, 3};
    auto copy = auto(v);  // decay-copy
    copy[0] = 100;
    check("auto(x)", v[0] == 1 && copy[0] == 100);

    Matrix m(2, 3);
    m[1, 2] = 7;
    check("multidimensional operator[]", m.data[5] == 7);

    check("static operator()", Twice{}(21) == 42 && Twice::operator()(1) == 2);

    return failures ? 1 : 0;
}
