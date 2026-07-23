# ConstexprJIT

This project is a proof-of-concept compile-time native code generator and JIT loader written in C++23. 

It parses a small mathematical language, constructs an arena-based AST, and emits native x86-64 machine code entirely during compilation using `consteval`. At runtime, the application performs only executable-memory allocation, relocation, and symbol resolution before invoking the generated code directly.

The project explores several systems programming concepts:

* Employs a zero-heap-allocation scanner and a precedence-climbing parser that outputs an array-backed AST at compile-time.
* Emits raw opcode byte streams for native x86-64 SSE2 instructions. Loads IEEE 754 double constants via `std::bit_cast` and general-purpose registers.
* Relocation placeholders for C math functions are emitted at compile time and resolved at runtime via string lookup.
* Allocates read/write memory, copies the byte stream, patches relocations, and transitions the page to read/execute for W^X compliance.

---

## Execution Pipeline

### Compile-Time (`consteval`)
1. Scans input string into a list of zero-copy tokens.
2. Converts tokens into a flat AST array using precedence climbing and populates a compile-time symbol table for `let` variable bindings.
3. Traverses the AST, allocates `XMM` registers, emits x86-64 SSE2 opcodes into a `std::array<uint8_t, N>`, and records relocation entries for external library calls.

### Runtime
1. Requests a page-aligned memory buffer from the OS kernel.
2. Queries OS dynamic linkers by string name to resolve function pointer addresses for recorded relocations.
3. Overwrites relocation placeholders in memory, changes permissions from RW to RX, and executes the JIT-compiled function via a function pointer call.

---

## Usage

### Requirements
* **Compiler:** GCC 13+, Clang 16+, or MSVC 2022 (v17.6+) with C++23 support.
* **Build System:** CMake 3.28+ and Ninja.
* **Target Architecture:** x86-64.

### Build Instructions

Example usage is included in `main.cpp`.

```bash
mkdir build && cd build
cmake -G Ninja ..
ninja
./constexpr_jit_runner
```