// C++26 contracts (P2900): preconditions (pre), postconditions (post) and
// assertions (contract_assert), with a user-defined violation handler.
#include <version>
#ifndef __cpp_contracts
#error "contracts are not supported"
#endif
#ifndef __cpp_lib_print
#error "std::print is not supported"
#endif

#include <contracts>
#include <print>
#include <string_view>
#include <vector>

static int failures = 0;
static int violations = 0;

static void check(std::string_view name, bool ok)
{
    std::println("{}: {}", ok ? "OK" : "NG", name);
    if (!ok) {
        failures++;
    }
}

static std::string_view kindName(std::contracts::assertion_kind kind)
{
    switch (kind) {
    case std::contracts::assertion_kind::pre:
        return "pre";
    case std::contracts::assertion_kind::post:
        return "post";
    case std::contracts::assertion_kind::assert:
        return "contract_assert";
    default:
        return "unknown";
    }
}

// Replaces the default contract-violation handler
void handle_contract_violation(const std::contracts::contract_violation &v)
{
    violations++;
    std::println("  violation: {} ({}) at line {}", kindName(v.kind()),
        v.comment(), v.location().line());
}

// Precondition: the divisor is not zero
int divide(int a, int b)
    pre(b != 0)
{
    return a / b;
}

// Postcondition: the result is not negative ("r" names the return value)
int absolute(int x)
    post(r: r >= 0)
{
    return x < 0 ? -x : x;
}

// A broken function: its postcondition fails for negative input
int brokenAbsolute(int x)
    post(r: r >= 0)
{
    return x;
}

// Precondition and assertion in the body
int at(const std::vector<int> &v, std::size_t i)
    pre(i < v.size())
{
    int value = (i < v.size()) ? v[i] : 0;
    contract_assert(value >= 0);
    return value;
}

int main()
{
    // Contracts that hold: no violation
    violations = 0;
    check("pre holds: divide(10, 2) == 5", divide(10, 2) == 5 && violations == 0);
    check("post holds: absolute(-3) == 3", absolute(-3) == 3 && violations == 0);

    std::vector<int> v{1, 2, 3};
    check("pre and contract_assert hold: at(v, 1) == 2", at(v, 1) == 2 && violations == 0);

    // Contracts that fail: the handler is called once each
    violations = 0;
    brokenAbsolute(-5);
    check("post violation is detected", violations == 1);

    violations = 0;
    at(v, 10);
    check("pre violation is detected", violations == 1);

    std::vector<int> neg{-1};
    violations = 0;
    at(neg, 0);
    check("contract_assert violation is detected", violations == 1);

    return failures > 0;
}

// CompileOptions[g++]: -fcontracts -fcontract-evaluation-semantic=observe
