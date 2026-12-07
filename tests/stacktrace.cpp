#include <version>
#ifndef __cpp_lib_stacktrace
#error "std::stacktrace is not supported"
#endif
#ifndef __cpp_lib_print
#error "std::print is not supported"
#endif

#include <print>
#include <stacktrace>

void trace()
{
    std::print("{}", std::stacktrace::current());
}

int main()
{
    trace();
    return 0;
}

// CompileOptions[g++, clang++]: -lstdc++exp
