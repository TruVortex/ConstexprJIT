#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>

import runtime;
import constexpr_jit;

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

const void *resolve_symbol(std::string_view name) {
    std::string name_str(name);
#if defined(_WIN32)
    HMODULE h_ucrt = GetModuleHandleA("ucrtbase.dll");
    if (h_ucrt) {
        FARPROC addr = GetProcAddress(h_ucrt, name_str.c_str());
        if (addr) {
            return reinterpret_cast<const void *>(addr);
        }
    }
    HMODULE h_msvcrt = GetModuleHandleA("msvcrt.dll");
    if (h_msvcrt) {
        FARPROC addr = GetProcAddress(h_msvcrt, name_str.c_str());
        if (addr) {
            return reinterpret_cast<const void *>(addr);
        }
    }
    HMODULE h_exe = GetModuleHandleA(NULL);
    if (h_exe) {
        FARPROC addr = GetProcAddress(h_exe, name_str.c_str());
        if (addr) {
            return reinterpret_cast<const void *>(addr);
        }
    }
    return nullptr;
#else
    void *handle = dlopen(nullptr, RTLD_NOW);
    if (!handle) {
        return nullptr;
    }
    return dlsym(handle, name_str.c_str());
#endif
}

constexpr auto compiled_program = []() {
    constexpr std::string_view code = "let x = 3.0\n"
                                      "let y = 4.0\n"
                                      "return sin(x) * cos(y) + sqrt(x)";
    auto res = jit::compile<512>(code);
    if (!res) {
        return jit::CompiledBinary<512>{};
    }
    return *res;
}();

static_assert(compiled_program.code_size > 0, "Compilation failed");

int main() {
    try {
        std::cout << "Compilation succeeded." << std::endl;
        std::cout << "Generated machine code size: "
                  << compiled_program.code_size << " bytes." << std::endl;
        std::cout << "Active relocation count: "
                  << compiled_program.relocation_count << std::endl;
        jit::RuntimeMemory mem(4096);
        mem.write(std::span<const std::uint8_t>(compiled_program.code.data(),
                                                compiled_program.code_size));
        for (std::size_t i = 0; i < compiled_program.relocation_count; ++i) {
            const auto &reloc = compiled_program.relocations[i];
            std::cout << "Resolving symbol '" << reloc.symbol << "' at offset "
                      << reloc.offset << "..." << std::endl;
            const void *symbol_addr = resolve_symbol(reloc.symbol);
            if (!symbol_addr) {
                throw std::runtime_error("Failed to resolve symbol: " +
                                         std::string(reloc.symbol));
            }
            mem.apply_relocation(reloc.offset, symbol_addr);
        }
        mem.make_executable();
        using JitFunctionPtr = double (*)();
        auto jit_func = reinterpret_cast<JitFunctionPtr>(mem.data());
        std::cout << "Invoking JIT compiled function..." << std::endl;
        double actual_result = jit_func();
        double expected_result = std::sin(3.0) * std::cos(4.0) + std::sqrt(3.0);
        std::cout << std::fixed << std::setprecision(8);
        std::cout << "JIT Output : " << actual_result << std::endl;
        std::cout << "C++ Output : " << expected_result << std::endl;
        if (std::abs(actual_result - expected_result) < 1e-7) {
            std::cout << "Execution verified successfully!" << std::endl;
        } else {
            std::cerr << "Output mismatch!" << std::endl;
            return 1;
        }
    } catch (const std::exception &ex) {
        std::cerr << "Exception during execution: " << ex.what() << std::endl;
        return 1;
    }
    return 0;
}