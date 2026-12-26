# C++ Libraries & Header Files — Complete Guide

Understanding how C++ turns `.hpp` and `.cpp` files into a runnable `.exe` is the #1 unlock for mastering large systems projects.

---

## 1. The 4 Stages of Building a C++ Program

```text
  file.cpp + #include "file.hpp"
            │
            ▼  (1) Preprocessor (g++ -E)
      Translation Unit (.ii)  ── expands #include, #define, #ifdef
            │
            ▼  (2) Compiler (g++ -S)
         Assembly (.s)        ── checks types/syntax, optimizes, emits CPU asm
            │
            ▼  (3) Assembler (g++ -c)
        Object File (.o)      ── machine code + unresolved symbol table
            │
            ▼  (4) Linker (ld / g++)
      Executable (.exe)       ── resolves symbols across .o, .a, .dll
```

Try inspecting each stage right now with GCC:
```powershell
g++ -E 00_fundamentals/src/shapes.cpp -I00_fundamentals/include -o build/shapes.ii
g++ -S -O2 -masm=intel 00_fundamentals/src/shapes.cpp -I00_fundamentals/include -o build/shapes.s
g++ -c -O2 00_fundamentals/src/shapes.cpp -I00_fundamentals/include -o build/shapes.o
nm -C build/shapes.o
```

---

## 2. Header Files (`.hpp` / `.h`) vs Source Files (`.cpp`)

| Header File (`.hpp`) | Source File (`.cpp`) |
|----------------------|----------------------|
| **Declarations** (the contract / API) | **Definitions** (the implementation) |
| Class definitions, function prototypes, `struct`s, `enum`s, constants (`inline constexpr`), **templates** | Function bodies, member function bodies, global variable definitions |
| Included via `#include` in many `.cpp` files | Compiled **once** into its own `.o` object file |

### Why separate them?
1. **Faster compile times:** Change `shapes.cpp` → only `shapes.o` recompiles and relinks. Everything else stays cached.
2. **Encapsulation:** Users see *what* your library does, not *how*.
3. **Avoid duplicate symbols (ODR):** Putting a non-`inline` function *definition* in a header included by 2 `.cpp` files causes `multiple definition of '...'` at link time.

### Include Guards vs `#pragma once`
If `a.hpp` and `b.hpp` both include `types.hpp`, the preprocessor would paste `types.hpp` twice and fail with redefinition errors. Prevent that with either:

```cpp
// Traditional, 100% standard C++:
#ifndef MY_PROJECT_TYPES_HPP
#define MY_PROJECT_TYPES_HPP
// ... declarations ...
#endif
```
or (supported by GCC, Clang, MSVC):
```cpp
#pragma once
// ... declarations ...
```

### The One Definition Rule (ODR)
- **Declarations** may appear many times across translation units.
- **Definitions** of normal functions and global variables must appear **exactly once** across the whole program.
- **Exceptions allowed in headers:**
  - `inline` functions and `inline` variables (C++17+)
  - Class / struct / enum definitions (must be identical everywhere)
  - `constexpr` functions and variables (implicitly `inline`)
  - Templates (compiler must see the full body at instantiation time!)

### Forward Declarations & Breaking Circular Includes
If `class A` only stores a pointer or reference to `B` (`B*` or `B&`), you do **not** need `#include "b.hpp"` inside `a.hpp`! Just write:
```cpp
class B; // forward declaration: tells the compiler B is a type

class A {
    B* partner; // pointer size is fixed (8 bytes on 64-bit)
public:
    void link(B& b);
};
```
Then put `#include "b.hpp"` inside `a.cpp`. This cuts compile times and breaks circular include cycles (`A.hpp` ↔ `B.hpp`).

### `#include <...>` vs `#include "..."`
- `#include <vector>` searches **system/compiler** include paths (and `-I` paths).
- `#include "shapes.hpp"` searches the **current file's directory first**, then `-I` paths, then system paths.

---

## 3. Everything About C++ Libraries

There are **4 kinds** of libraries you'll meet in C++:

### A. The C++ Standard Library (STL)
Ships with GCC (`libstdc++`). Organized into headers:
- **Containers:** `<vector>`, `<array>`, `<string>`, `<unordered_map>`, `<map>`, `<deque>`, `<queue>`, `<set>`
- **Algorithms & Ranges:** `<algorithm>`, `<numeric>`, `<ranges>`
- **Memory & Smart Pointers:** `<memory>` (`std::unique_ptr`, `std::shared_ptr`, `std::weak_ptr`)
- **Concurrency:** `<thread>`, `<mutex>`, `<atomic>`, `<condition_variable>`, `<future>`
- **I/O & Filesystem:** `<iostream>`, `<fstream>`, `<sstream>`, `<filesystem>`
- **Time & Utilities:** `<chrono>`, `<optional>`, `<variant>`, `<tuple>`, `<functional>`, `<format>`

### B. Header-Only Libraries
Everything lives in `.hpp` files (with `inline` functions or templates). Examples: `nlohmann/json`, `Eigen`, `fmt` (optional), `catch2`.
- **Pros:** Drop in the header and `#include` it — no linking step!
- **Cons:** Slower compile times on large projects.

### C. Static Libraries (`.a` on GCC/Linux/MinGW, `.lib` on MSVC)
An archive of compiled `.o` files bundled with `ar`.
- **Linked at compile time** — code is copied directly into your `.exe`.
- **Pros:** Zero runtime DLL dependency, linker can dead-strip unused code.
- **Cons:** Larger `.exe`; updating the library requires relinking.

How we build `libminipandas.a` in this repo:
```powershell
g++ -std=c++20 -O2 -I04_mini_pandas/include -c 04_mini_pandas/src/dataframe.cpp -o build/dataframe.o
ar rcs build/libminipandas.a build/dataframe.o
g++ -std=c++20 -O2 -I04_mini_pandas/include 04_mini_pandas/src/main.cpp -Lbuild -lminipandas -o bin/04_mini_pandas.exe
```
> **Important GCC Flag Order:** Put `-l<lib>` **after** the `.cpp`/`.o` files that use it! The linker resolves undefined symbols left-to-right.

### D. Shared / Dynamic Libraries (`.dll` on Windows, `.so` on Linux, `.dylib` on macOS)
Loaded at **runtime** by the OS loader.
- **Build one with GCC on Windows:**
  ```powershell
  g++ -shared -fPIC math_lib.cpp -o math_lib.dll -Wl,--out-implib,libmath_lib.dll.a
  g++ main.cpp -L. -lmath_lib -o app.exe
  ```
- **Pros:** Small `.exe`, multiple programs share one copy in RAM, hot-swap bug fixes.
- **Cons:** DLL-hell / version mismatch (ABI compatibility), `.dll` must be next to `.exe` or on `PATH`.

---

## 4. Essential Compiler & Linker Flags Cheatsheet

| Flag | Meaning |
|------|---------|
| `-I path/to/include` | Add header search directory |
| `-L path/to/lib` | Add library search directory |
| `-l foo` | Link `libfoo.a` or `libfoo.dll.a` (drop `lib` prefix & extension) |
| `-std=c++20` / `-std=c++23` | Choose C++ standard |
| `-Wall -Wextra -Wpedantic` | Turn on strict warnings (catch bugs early!) |
| `-O0` / `-O2` / `-O3` | Optimization level (`-O0` for debugging, `-O2` default release) |
| `-g` | Embed DWARF debug info for GDB & `addr2line` |
| `-pg` | Instrument functions for `gprof` CPU profiling |
| `-static` | Statically link libstdc++/libgcc into standalone `.exe` |
| `-DNDEBUG` | Disable `assert()` macros for release builds |

---

## 5. Name Mangling & `extern "C"`

C++ supports function overloading (`void print(int)` and `void print(double)`), so the compiler **mangles** names into unique linker symbols like `_Z5printi` and `_Z5printd`.

Use `nm` and `c++filt` to see this live:
```powershell
nm build/shapes.o
nm -C build/shapes.o   # -C demangles C++ symbols back to human-readable signatures!
```

When exposing C++ code to C, Python (`ctypes`), Rust, or DLL callers, disable mangling with:
```cpp
extern "C" {
    int add_numbers(int a, int b);
}
```
Now the linker symbol is literally `add_numbers`.
