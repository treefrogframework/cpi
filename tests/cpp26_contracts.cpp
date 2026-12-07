// C++26 contracts (P2900): preconditions (pre), postconditions (post) and
// assertions (contract_assert), with a user-defined violation handler.
#include <version>
#if !defined(__cpp_contracts) || __cpp_contracts < 202502L
#error "contracts are not supported"
#endif
#ifndef __cpp_lib_print
#error "std::print is not supported"
#endif

#include <contracts>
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

// Thrown by the violation handler
struct ContractError {
    std::string kind;  // "pre", "post" or "contract_assert"
};

// Replaces the default contract-violation handler
void handle_contract_violation(const std::contracts::contract_violation &v)
{
    std::println("  violation: {} ({}) at line {}", kindName(v.kind()),
        v.comment(), v.location().line());
    throw ContractError{std::string(kindName(v.kind()))};
}

// Calls f and returns the kind of the contract it broke, or "" if none
template <typename F>
static std::string violationOf(F f)
{
    try {
        f();
    } catch (const ContractError &e) {
        return e.kind;
    }
    return "";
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
    int value = v[i];  // not reached when the precondition fails
    contract_assert(value >= 0);
    return value;
}

int main()
{
    // Contracts that hold: no violation
    std::vector<int> v{1, 2, 3};
    check("pre holds: divide(10, 2) == 5", divide(10, 2) == 5);
    check("post holds: absolute(-3) == 3", absolute(-3) == 3);
    check("pre and contract_assert hold: at(v, 1) == 2", at(v, 1) == 2);

    // Contracts that fail: the handler throws ContractError
    check("pre violation is detected",
        violationOf([] { divide(1, 0); }) == "pre");
    check("post violation is detected",
        violationOf([] { brokenAbsolute(-5); }) == "post");
    check("pre violation is detected (out of range)",
        violationOf([&] { at(v, 10); }) == "pre");

    std::vector<int> neg{-1};
    check("contract_assert violation is detected",
        violationOf([&] { at(neg, 0); }) == "contract_assert");

    return failures > 0;
}

