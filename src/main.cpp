#include <array>
#include <iostream>
#include <span>

import runtime;
import constexpr_jit;

int main() {
    constexpr std::array<std::uint8_t, 16> hello_jit_bytes = {
        0x48, 0xB8, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0xF0, 0x3F, // mov rax, 0x3FF0000000000000 (1.0)
        0x66, 0x48, 0x0F, 0x6E, 0xC0, // movq xmm0, rax
        0xC3                          // ret
    };

    try {
        std::cout << "Initializing JIT page allocation..." << std::endl;
        jit::RuntimeMemory mem(4096);

        std::cout << "Copying machine code bytes..." << std::endl;
        mem.write(hello_jit_bytes);

        std::cout << "Making memory executable..." << std::endl;
        mem.make_executable();

        std::cout << "Executing JIT function..." << std::endl;

        using JitFunctionPtr = double (*)();
        auto jit_func = reinterpret_cast<JitFunctionPtr>(mem.data());

        double result = jit_func();
        std::cout << "Execution completed. JIT Function returned: " << result
                  << std::endl;

    } catch (const std::exception &ex) {
        std::cerr << "Exception caught in JIT harness: " << ex.what()
                  << std::endl;
        return 1;
    }

    return 0;
}