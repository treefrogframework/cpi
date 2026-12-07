#include <version>
#ifndef __cpp_modules
#error "modules are not supported"
#endif
#ifndef __cpp_lib_modules
#error "import std is not supported"
#endif

import std;

int main()
{
    std::string msg = "Hello, Hola, Olá, 你好, こんにちは";
    std::cout << msg << std::endl;
    return 0;
}

// CompileOptions[clang++]: -fmodule-file=std=std.pcm
// CompileOptions[g++]: -fmodules --compile-std-module
