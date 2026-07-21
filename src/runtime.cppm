module;
#include <cstddef>
#include <cstdint>
#include <span>

export module runtime;

export namespace jit {
class RuntimeMemory {
  public:
    RuntimeMemory(std::size_t size);
    ~RuntimeMemory();

    // Prevent copying to prevent double-free bugs on JIT pages
    RuntimeMemory(const RuntimeMemory &) = delete;
    RuntimeMemory &operator=(const RuntimeMemory &) = delete;

    void write(std::span<const std::uint8_t> data);
    void apply_relocation(std::size_t offset, const void *function_address);
    void make_executable();

    [[nodiscard]] void *data() const { return m_address; }

  private:
    void *m_address = nullptr;
    std::size_t m_size = 0;
};
} // namespace jit