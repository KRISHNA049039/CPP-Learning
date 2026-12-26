# Storage Classes & Internal Memory Model

Every variable in C++ has two key properties:
1. **Storage Duration** — *when* its memory is allocated and freed.
2. **Linkage** — *where* its name is visible across `.cpp` files.

---

## 1. Process Memory Layout (Low Address → High Address)

When the OS loads your `.exe`, it maps virtual memory into segments:

```text
High Addresses
┌──────────────────────────────────┐
│  Stack  (grows ↓ downward)       │  Local variables, function args, return addrs
│        │                         │
│        ▼                         │
│   (unmapped gap / guard page)    │  Stack overflow hits here → crash!
│        ▲                         │
│        │                         │
│  Heap   (grows ↑ upward)         │  new / delete, malloc / free, std::vector data
├──────────────────────────────────┤
│  .bss   (zero-initialized)       │  Uninitialized globals & static locals
├──────────────────────────────────┤
│  .data  (initialized)            │  Initialized globals & static locals
├──────────────────────────────────┤
│  .rodata (read-only)             │  String literals ("hello"), const globals
├──────────────────────────────────┤
│  .text  (executable, read-only)  │  Compiled machine code instructions
└──────────────────────────────────┘
Low Addresses
```

Plus **TLS (Thread-Local Storage)** — each thread gets its own private copy of `thread_local` variables.

Run `.\bin\01_memory_internals.exe` to see the **actual runtime hex addresses** of every single segment, and run `size .\bin\00_fundamentals.exe` to see the exact byte sizes of `.text`, `.data`, and `.bss`!

---

## 2. All C++ Storage Classes

| Keyword | Storage Duration | Linkage | Where it lives | Notes |
|---------|------------------|---------|----------------|-------|
| *(none / local)* | Automatic | None | Stack (or CPU register) | Destroyed when scope `}` ends |
| `auto` | Automatic (pre-C++11) | — | — | **Since C++11**, `auto` means **type deduction**, NOT storage class! |
| `register` | Automatic | — | — | Deprecated in C++11, removed in C++17 (compiler optimizes registers better) |
| `static` (local variable) | Static (entire program) | None | `.data` or `.bss` | Initialized **once** (thread-safe since C++11!), keeps value across calls |
| `static` (global / free func) | Static | **Internal** (this `.cpp` only) | `.data` / `.bss` / `.text` | Prevents symbol collisions (prefer anonymous `namespace {}` in modern C++) |
| `static` (class member) | Static | External (with class) | `.data` or `.bss` | One shared variable across *all* instances of the class |
| `extern` | Static | **External** | `.data` / `.bss` | Declares a global defined in *another* `.cpp` file (`extern int g_count;`) |
| `thread_local` | Thread | Internal or External | TLS block per thread | Each `std::thread` gets its own isolated instance |
| `mutable` | Matches object | — | Inside object | Allows a member to be modified even inside a `const` member function (e.g., a mutex or cache!) |

### Quick Examples

```cpp
// File: storage_demo.cpp
extern int g_shared_config;     // Defined elsewhere (external linkage)

namespace {
    int file_private = 42;      // Internal linkage (modern replacement for file-scope static)
}

int next_id() {
    static int counter = 0;     // Initialized ONCE, lives in .bss/.data, persists across calls
    return ++counter;
}

thread_local int t_request_id = 0; // Each thread has its own independent copy

class Logger {
    mutable int read_count_ = 0; // Can be modified in const methods
public:
    void peek() const { ++read_count_; }
};
```

---

## 3. Alignment, Padding & Struct Layout

CPUs read memory fastest at **aligned addresses** (e.g., a 4-byte `int` at an address divisible by 4, an 8-byte `double` at an address divisible by 8). The compiler inserts invisible **padding bytes** to preserve alignment:

```cpp
struct BadLayout {     // sizeof == 24 bytes! (10 bytes wasted on padding!)
    char a;            // offset 0   (1 byte)
                       // padding: 7 bytes
    double b;          // offset 8   (8 bytes)
    char c;            // offset 16  (1 byte)
                       // padding: 7 bytes (tail padding to align array elements)
};

struct GoodLayout {    // sizeof == 16 bytes! (sort fields largest -> smallest)
    double b;          // offset 0   (8 bytes)
    char a;            // offset 8   (1 byte)
    char c;            // offset 9   (1 byte)
                       // padding: 6 bytes
};
```

### Cache Lines & False Sharing
Modern x86-64 CPUs move memory between RAM and L1/L2/L3 cache in **64-byte cache lines**.
If Thread 1 writes to `counter_a` and Thread 2 writes to `counter_b`, and both sit on the same 64-byte line, the CPU cores constantly invalidate each other's cache line (**false sharing**) — slowing multi-threaded code by **5×–20×**!
Fix: `alignas(64) std::atomic<uint64_t> counter;`. You'll benchmark this live in `02_cpu_profiling`!

---

## 4. Smart Pointers & Ownership (Modern C++)

Avoid raw `new`/`delete` in application code. Express ownership explicitly:
- `std::unique_ptr<T>` — **exclusive** ownership, zero overhead vs raw pointer, automatically calls `delete` on scope exit.
- `std::shared_ptr<T>` — **shared** ownership with atomic reference count (control block on heap).
- `std::weak_ptr<T>` — non-owning observer of a `shared_ptr` (breaks reference cycles that cause memory leaks!).
- Raw pointer `T*` or reference `T&` — **non-owning** borrow only.
