#include <windows.h>
#include <dbghelp.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <vector>

// ============================================================================
// 1. Fixed-size, recursion-free Heap Allocation Tracker (Leak Detector)
//    Note: MSYS2 UCRT64 GCC doesn't bundle libasan. Overloading global
//    operator new/delete lets us monitor every C++ heap allocation directly.
// ============================================================================
namespace tracker {

constexpr std::size_t kMaxSlots = 4096;

struct AllocRecord {
    void* ptr = nullptr;
    std::size_t size = 0;
    std::uint64_t id = 0;
    bool active = false;
};

struct State {
    AllocRecord slots[kMaxSlots]{};
    std::size_t total_allocs = 0;
    std::size_t total_frees = 0;
    std::size_t live_bytes = 0;
    std::size_t peak_bytes = 0;
    std::uint64_t next_id = 1;
    bool enabled = false;
    CRITICAL_SECTION cs;
    bool cs_init = false;
};

// Zero-initialized in .bss — immune to static initialization order fiasco!
State g_state;
thread_local bool g_in_hook = false;

void ensure_cs() {
    if (!g_state.cs_init) {
        InitializeCriticalSection(&g_state.cs);
        g_state.cs_init = true;
    }
}

void record_alloc(void* ptr, std::size_t size) {
    if (!g_state.enabled || g_in_hook || !ptr) return;
    g_in_hook = true;
    ensure_cs();
    EnterCriticalSection(&g_state.cs);
    for (auto& slot : g_state.slots) {
        if (!slot.active) {
            slot.ptr = ptr;
            slot.size = size;
            slot.id = g_state.next_id++;
            slot.active = true;
            break;
        }
    }
    ++g_state.total_allocs;
    g_state.live_bytes += size;
    if (g_state.live_bytes > g_state.peak_bytes) {
        g_state.peak_bytes = g_state.live_bytes;
    }
    LeaveCriticalSection(&g_state.cs);
    g_in_hook = false;
}

void record_free(void* ptr) {
    if (!ptr || g_in_hook || !g_state.cs_init) return;
    g_in_hook = true;
    EnterCriticalSection(&g_state.cs);
    for (auto& slot : g_state.slots) {
        if (slot.active && slot.ptr == ptr) {
            slot.active = false;
            g_state.live_bytes -= slot.size;
            ++g_state.total_frees;
            break;
        }
    }
    LeaveCriticalSection(&g_state.cs);
    g_in_hook = false;
}

void start() {
    ensure_cs();
    EnterCriticalSection(&g_state.cs);
    for (auto& slot : g_state.slots) slot.active = false;
    g_state.total_allocs = 0;
    g_state.total_frees = 0;
    g_state.live_bytes = 0;
    g_state.peak_bytes = 0;
    g_state.enabled = true;
    LeaveCriticalSection(&g_state.cs);
}

void stop_and_report(const char* label) {
    EnterCriticalSection(&g_state.cs);
    g_state.enabled = false;
    std::cout << "  [" << label << "]\n"
              << "    allocs=" << g_state.total_allocs
              << " frees=" << g_state.total_frees
              << " live_bytes=" << g_state.live_bytes
              << " peak_bytes=" << g_state.peak_bytes << "\n";
    int leak_count = 0;
    for (const auto& slot : g_state.slots) {
        if (slot.active) {
            ++leak_count;
            std::cout << "    LEAK detected! id=" << slot.id
                      << " addr=" << slot.ptr << " size=" << slot.size << " bytes\n";
        }
    }
    if (leak_count == 0) {
        std::cout << "    ZERO leaks detected.\n";
    }
    LeaveCriticalSection(&g_state.cs);
}

} // namespace tracker

// Global operator new / delete overloads
void* operator new(std::size_t size) {
    void* p = std::malloc(size ? size : 1);
    if (!p) throw std::bad_alloc();
    tracker::record_alloc(p, size);
    return p;
}

void* operator new[](std::size_t size) {
    void* p = std::malloc(size ? size : 1);
    if (!p) throw std::bad_alloc();
    tracker::record_alloc(p, size);
    return p;
}

void operator delete(void* ptr) noexcept {
    tracker::record_free(ptr);
    std::free(ptr);
}

void operator delete[](void* ptr) noexcept {
    tracker::record_free(ptr);
    std::free(ptr);
}

void operator delete(void* ptr, std::size_t) noexcept {
    tracker::record_free(ptr);
    std::free(ptr);
}

void operator delete[](void* ptr, std::size_t) noexcept {
    tracker::record_free(ptr);
    std::free(ptr);
}

// ============================================================================
// 2. Process Memory Segment Inspection
// ============================================================================
int g_initialized_global = 42;      // .data segment
int g_uninitialized_global;         // .bss segment (zero-initialized)
const char* g_ro_literal = "hello"; // pointer in .data, literal in .rodata
thread_local int t_tls_var = 7;     // TLS (thread-local storage)

__declspec(noinline) void show_stack_growth(int depth, uintptr_t prev_addr) {
    volatile int local = depth;
    uintptr_t curr = reinterpret_cast<uintptr_t>(&local);
    std::cout << "    depth=" << depth << " stack_addr=0x" << std::hex << curr << std::dec;
    if (prev_addr != 0) {
        std::ptrdiff_t delta = static_cast<std::ptrdiff_t>(curr) - static_cast<std::ptrdiff_t>(prev_addr);
        std::cout << " (delta=" << delta << " bytes -> grows "
                  << (delta < 0 ? "DOWN" : "UP") << ")";
    }
    std::cout << "\n";
    if (depth < 3) {
        show_stack_growth(depth + 1, curr);
    }
}

// ============================================================================
// 3. Struct Alignment & Padding
// ============================================================================
struct BadLayout {
    char a;
    double b;
    char c;
};

struct GoodLayout {
    double b;
    char a;
    char c;
};

// ============================================================================
// 4. Safe Hex Memory Dumper (inspect raw bytes, endianness, float bits)
// ============================================================================
void hex_dump(const void* data, std::size_t size, const char* title) {
    std::cout << "  [" << title << "] (" << size << " bytes at " << data << ")\n";
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    for (std::size_t i = 0; i < size; i += 16) {
        std::cout << "    0x" << std::hex << std::setw(4) << std::setfill('0') << i << ": ";
        for (std::size_t j = 0; j < 16; ++j) {
            if (i + j < size) {
                std::cout << std::setw(2) << std::setfill('0')
                          << static_cast<int>(bytes[i + j]) << " ";
            } else {
                std::cout << "   ";
            }
        }
        std::cout << " |";
        for (std::size_t j = 0; j < 16 && i + j < size; ++j) {
            char ch = static_cast<char>(bytes[i + j]);
            std::cout << ((ch >= 32 && ch < 127) ? ch : '.');
        }
        std::cout << "|\n";
    }
    std::cout << std::dec << std::setfill(' ');
}

// ============================================================================
// 5. Simple Arena (Bump) Allocator vs Heap new/delete
// ============================================================================
class ArenaAllocator {
public:
    explicit ArenaAllocator(std::size_t capacity)
        : buffer_(static_cast<std::uint8_t*>(std::malloc(capacity))),
          capacity_(capacity),
          offset_(0) {}

    ~ArenaAllocator() { std::free(buffer_); }

    ArenaAllocator(const ArenaAllocator&) = delete;
    ArenaAllocator& operator=(const ArenaAllocator&) = delete;

    void* alloc(std::size_t size, std::size_t alignment = alignof(std::max_align_t)) {
        std::size_t aligned = (offset_ + (alignment - 1)) & ~(alignment - 1);
        if (aligned + size > capacity_) return nullptr;
        void* ptr = buffer_ + aligned;
        offset_ = aligned + size;
        return ptr;
    }

    void reset() { offset_ = 0; }
    std::size_t used() const { return offset_; }

private:
    std::uint8_t* buffer_;
    std::size_t capacity_;
    std::size_t offset_;
};

// ============================================================================
// 6. Windows Crash Minidump Generator (MiniDumpWriteDump)
// ============================================================================
LONG WINAPI write_crash_minidump(EXCEPTION_POINTERS* exc) {
    HANDLE file = CreateFileA("crash_dump.dmp", GENERIC_WRITE, 0, nullptr,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION info{};
        info.ThreadId = GetCurrentThreadId();
        info.ExceptionPointers = exc;
        info.ClientPointers = FALSE;
        BOOL ok = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(),
                                    file, MiniDumpNormal, &info, nullptr, nullptr);
        CloseHandle(file);
        if (ok) {
            std::cerr << "\n[CRASH HANDLER] Wrote minidump to crash_dump.dmp!\n";
            std::cerr << "  Fault RIP = 0x" << std::hex
                      << exc->ContextRecord->Rip << std::dec << "\n";
            std::cerr << "  Inspect line with: addr2line -e bin/01_memory_internals.exe -f -C 0x"
                      << std::hex << exc->ContextRecord->Rip << std::dec << "\n";
        }
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

__declspec(noinline) void trigger_controlled_crash() {
    std::cout << "\nTriggering intentional null-pointer dereference to produce crash_dump.dmp...\n";
    volatile int* bad_ptr = nullptr;
    *bad_ptr = 123;
}

int main(int argc, char* argv[]) {
    if (argc > 1 && std::string(argv[1]) == "--crash-dump") {
        SetUnhandledExceptionFilter(write_crash_minidump);
        trigger_controlled_crash();
        return 0;
    }

    std::cout << "=== 01: Internal Memory Model, Allocators, Leaks & Hex Dumps ===\n\n";

    // 1. Memory segments
    std::cout << "[1] Runtime Process Memory Segment Addresses\n";
    static int s_local_init = 1;
    static int s_local_bss;
    auto heap_int = std::make_unique<int>(123);
    int stack_int = 7;
    std::cout << "  .text   (code / &main)         : " << reinterpret_cast<void*>(&main) << "\n";
    std::cout << "  .rodata (\"hello\" literal)      : " << static_cast<const void*>(g_ro_literal) << "\n";
    std::cout << "  .data   (g_initialized_global) : " << &g_initialized_global << "\n";
    std::cout << "  .data   (static local init)    : " << &s_local_init << "\n";
    std::cout << "  .bss    (g_uninitialized)      : " << &g_uninitialized_global << "\n";
    std::cout << "  .bss    (static local zero)    : " << &s_local_bss << "\n";
    std::cout << "  TLS     (thread_local var)     : " << &t_tls_var << "\n";
    std::cout << "  Heap    (unique_ptr<int>)      : " << heap_int.get() << "\n";
    std::cout << "  Stack   (local int)            : " << &stack_int << "\n\n";

    std::cout << "  Stack growth direction:\n";
    show_stack_growth(1, 0);
    std::cout << "\n";

    // 2. Padding & Alignment
    std::cout << "[2] Struct Padding & Alignment\n";
    std::cout << "  BadLayout  {char, double, char}: sizeof=" << sizeof(BadLayout)
              << " alignof=" << alignof(BadLayout)
              << " offsets=(" << offsetof(BadLayout, a) << ","
              << offsetof(BadLayout, b) << "," << offsetof(BadLayout, c) << ")\n";
    std::cout << "  GoodLayout {double, char, char}: sizeof=" << sizeof(GoodLayout)
              << " alignof=" << alignof(GoodLayout)
              << " offsets=(" << offsetof(GoodLayout, b) << ","
              << offsetof(GoodLayout, a) << "," << offsetof(GoodLayout, c) << ")\n\n";

    // 3. Raw Hex Memory Dump
    std::cout << "[3] Hex Memory Dump (endianness & object bytes)\n";
    struct Sample {
        std::uint32_t magic = 0x12345678;
        float pi = 3.1415926f;
        char tag[8] = "CPPLAB!";
    } sample;
    hex_dump(&sample, sizeof(sample), "Sample struct (notice little-endian 78 56 34 12!)");
    std::cout << "\n";

    // 4. Custom operator new/delete Leak Detector
    std::cout << "[4] Custom Allocation Tracker & Leak Detector\n";
    tracker::start();
    {
        auto clean = std::make_unique<std::uint64_t[]>(10);
        clean[0] = 0xDEADBEEF;
    }
    tracker::stop_and_report("Clean RAII block");

    tracker::start();
    int* intentional_leak = new int[32]; // 128 bytes leaked!
    // Compiler barrier prevents GCC from eliding the new[]/delete[] pair
    asm volatile("" : "+r"(intentional_leak) : : "memory");
    intentional_leak[0] = 7;
    tracker::stop_and_report("Intentional leak demo (caught below!)");
    // Now actually free it so OS stays tidy (tracker already disabled)
    delete[] intentional_leak;
    std::cout << "\n";

    // 5. Arena Allocator vs Heap new/delete Benchmark
    std::cout << "[5] Arena (Bump) Allocator vs Heap new/delete (200,000 x 32-byte allocs)\n";
    constexpr int N = 200000;
    {
        auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < N; ++i) {
            volatile char* p = new char[32];
            p[0] = static_cast<char>(i);
            delete[] const_cast<char*>(p);
        }
        auto t1 = std::chrono::steady_clock::now();
        auto ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        std::cout << "  Standard new/delete : " << std::fixed << std::setprecision(2) << ms << " ms\n";
    }
    {
        ArenaAllocator arena(N * 32);
        auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < N; ++i) {
            volatile char* p = static_cast<char*>(arena.alloc(32, 8));
            p[0] = static_cast<char>(i);
        }
        arena.reset(); // frees ALL 200,000 objects in O(1)!
        auto t1 = std::chrono::steady_clock::now();
        auto ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        std::cout << "  Arena bump alloc    : " << std::fixed << std::setprecision(2) << ms
                  << " ms (O(1) bulk reset!)\n";
    }

    std::cout << "\nTip: run '.\\bin\\01_memory_internals.exe --crash-dump' to generate crash_dump.dmp!\n";
    return 0;
}
