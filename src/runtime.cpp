module;
#include <cstddef> // Added: Required for std::size_t
#include <cstdint> // Added: Required for std::uint8_t / std::uintptr_t
#include <cstring>
#include <span> // Added: Required for std::span in RuntimeMemory::write
#include <stdexcept>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

module runtime;

namespace jit {

RuntimeMemory::RuntimeMemory(std::size_t size) : m_size(size) {
#if defined(_WIN32)
    m_address =
        VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!m_address) {
        throw std::runtime_error("VirtualAlloc failed");
    }
#else
    m_address = mmap(nullptr, size, PROT_READ | PROT_WRITE,
                     MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
    if (m_address == MAP_FAILED) {
        throw std::runtime_error("mmap failed");
    }
#endif
}

RuntimeMemory::~RuntimeMemory() {
    if (m_address) {
#if defined(_WIN32)
        VirtualFree(m_address, 0, MEM_RELEASE);
#else
        munmap(m_address, m_size);
#endif
    }
}

void RuntimeMemory::write(std::span<const std::uint8_t> data) {
    if (data.size() > m_size) {
        throw std::runtime_error("JIT buffer overflow");
    }
    std::memcpy(m_address, data.data(), data.size());
}

void RuntimeMemory::apply_relocation(std::size_t offset,
                                     const void *function_address) {
    if (offset + sizeof(void *) > m_size) {
        throw std::runtime_error("Relocation write out of bounds");
    }
    auto *patch_location = reinterpret_cast<std::uintptr_t *>(
        static_cast<std::uint8_t *>(m_address) + offset);
    *patch_location = reinterpret_cast<std::uintptr_t>(function_address);
}

void RuntimeMemory::make_executable() {
#if defined(_WIN32)
    DWORD old_protect;
    if (!VirtualProtect(m_address, m_size, PAGE_EXECUTE_READ, &old_protect)) {
        throw std::runtime_error("VirtualProtect to PAGE_EXECUTE_READ failed");
    }
#else
    if (mprotect(m_address, m_size, PROT_READ | PROT_EXEC) != 0) {
        throw std::runtime_error("mprotect to PROT_READ | PROT_EXEC failed");
    }
#endif
}
}