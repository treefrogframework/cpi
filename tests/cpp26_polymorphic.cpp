// C++26 std::polymorphic (P3019): owns an object of a base class or of a
// class derived from it on the heap, with value semantics. Copying copies
// the owned object as its derived class (deep copy), unlike std::unique_ptr
// which can not be copied.
#include <version>
#ifndef __cpp_lib_polymorphic
#error "std::polymorphic is not supported"
#endif
#ifndef __cpp_lib_print
#error "std::print is not supported"
#endif

#include <memory>
#include <numbers>
#include <print>
#include <string>
#include <string_view>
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

struct Shape {
    virtual ~Shape() = default;
    virtual double area() const = 0;
    virtual std::string name() const = 0;
};

struct Circle : Shape {
    double r;
    explicit Circle(double r) : r(r) { }
    double area() const override { return std::numbers::pi * r * r; }
    std::string name() const override { return "Circle"; }
};

struct Rectangle : Shape {
    double w, h;
    Rectangle(double w, double h) : w(w), h(h) { }
    double area() const override { return w * h; }
    std::string name() const override { return "Rectangle"; }
};

int main()
{
    // A vector of shapes with value semantics
    std::vector<std::polymorphic<Shape>> shapes;
    shapes.emplace_back(std::in_place_type<Circle>, 1.0);
    shapes.emplace_back(std::in_place_type<Rectangle>, 2.0, 3.0);

    double total = 0;
    for (const auto &s : shapes) {
        std::println("  {}: area {:.3f}", s->name(), s->area());
        total += s->area();
    }
    check("polymorphic: virtual call through ->",
        shapes[1]->name() == "Rectangle" && shapes[1]->area() == 6.0);
    check("polymorphic: sum of the areas", total > 9.14 && total < 9.15);

    // Copying the vector copies each shape as its derived class
    // (std::vector<std::unique_ptr<Shape>> can not be copied at all)
    std::vector<std::polymorphic<Shape>> copy = shapes;
    check("polymorphic: copy keeps the derived class",
        copy[0]->name() == "Circle" && copy[1]->name() == "Rectangle");
    check("polymorphic: copy owns other objects", &*copy[0] != &*shapes[0]);

    // Changing the copy leaves the original as it is
    copy[0] = std::polymorphic<Shape>(std::in_place_type<Rectangle>, 1.0, 1.0);
    check("polymorphic: assignment changes only the copy",
        copy[0]->name() == "Rectangle" && shapes[0]->name() == "Circle");

    // After a move the source is valueless
    std::polymorphic<Shape> p(std::in_place_type<Circle>, 2.0);
    std::polymorphic<Shape> q = std::move(p);
    check("polymorphic: move takes the object", q->name() == "Circle");
    check("polymorphic: moved-from is valueless", p.valueless_after_move());

    return failures > 0;
}

// CompileOptions: -std=c++2c
