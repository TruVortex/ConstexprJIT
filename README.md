# ConstexprJIT

This project is a proof-of-concept compile-time native code generator and JIT loader written in C++23. It parses a custom imperative language, constructs an arena-based AST, and emits x86-64 machine code entirely during compilation using `consteval`. At runtime, the application performs only memory allocation, relocation, and symbol resolution before invoking the generated code directly.

The project explores several systems programming concepts:

* Implementing a zero-heap-allocation scanner and precedence-climbing parser
* Emitting raw opcode byte streams for native x86-64 SSE2
* Resolving relocation placeholders at runtime which were emitted at compile time
* Following W^X compliance

---

## Execution

### Compile-Time
1. Scans input string into a list of zero-copy tokens.
2. Converts tokens into a flat AST array using precedence climbing and populates a compile-time symbol table for `let` bindings.
3. Traverses the AST, allocates `XMM` registers, emits x86-64 SSE2 opcodes, and records relocation entries for external library calls.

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
