// C++26 std::indirect (P3019): owns one object of T on the heap, with value
// semantics. Copying copies the owned object (deep copy), comparison
// compares the owned values, and const is passed on to it, unlike
// std::unique_ptr.
#include <version>
#ifndef __cpp_lib_indirect
#error "std::indirect is not supported"
#endif
#ifndef __cpp_lib_print
#error "std::print is not supported"
#endif

#include <memory>
#include <print>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

static int failures = 0;

static void check(std::string_view name, bool ok)
{
    std::println("{}: {}", ok ? "OK" : "NG", name);
    if (!ok) {
        failures++;
    }
}

struct Person {
    std::string name;
    int age;
};

// A class with a member on the heap: with std::indirect the default copy
// and comparison work, so no user-defined copy constructor is needed.
struct Team {
    std::indirect<std::vector<std::string>> members;
};

int main()
{
    std::indirect<Person> a(std::in_place, "Alice", 30);
    check("indirect: access with * and ->", (*a).name == "Alice" && a->age == 30);

    // Copy is a deep copy: changing the copy leaves the original as it is
    std::indirect<Person> b = a;
    b->age = 31;
    check("indirect: copy is a deep copy", a->age == 30 && b->age == 31);
    check("indirect: copy owns another object", &*a != &*b);

    // Comparison compares the owned values
    std::indirect<int> x(42), y(42), z(7);
    check("indirect: == compares the values", x == y && x != z);
    check("indirect: <=> compares the values", z < x);
    check("indirect: compares with a plain value", x == 42);

    // const is passed on: a const indirect gives a const T
    const std::indirect<int> c(1);
    check("indirect: const propagates", std::is_same_v<decltype(*c), const int &>);

    // After a move the source is valueless
    std::indirect<Person> moved = std::move(a);
    check("indirect: move takes the object", moved->name == "Alice");
    check("indirect: moved-from is valueless", a.valueless_after_move());

    // A class with an indirect member copies it deeply by default
    Team t1;  // the default constructor makes an empty vector on the heap
    t1.members->push_back("Ann");
    t1.members->push_back("Bob");
    Team t2 = t1;
    t2.members->push_back("Carol");
    check("indirect: member copied deeply by default copy",
        t1.members->size() == 2 && t2.members->size() == 3);

    return failures > 0;
}

// CompileOptions: -std=c++2c
