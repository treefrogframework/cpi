#include <version>
#ifndef __cpp_lib_stacktrace
#error "std::stacktrace is not supported"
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

// CompileOptions: -lstdc++exp
