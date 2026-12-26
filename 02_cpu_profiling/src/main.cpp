#include <windows.h>
#include <psapi.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <random>
#include <thread>
#include <vector>

// Compiler barrier: prevents GCC -O2 from dead-code-eliminating benchmark results
template <typename T>
inline void do_not_optimize(const T& value) {
    asm volatile("" : : "r,m"(value) : "memory");
}

static uint64_t filetime_to_u64(const FILETIME& ft) {
    return (static_cast<uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}

// ============================================================================
// 1. CPU Cache Locality (Row-Major vs Column-Major)
// ============================================================================
__attribute__((noinline)) uint64_t sum_row_major(const std::vector<int>& mat, int N) {
    uint64_t sum = 0;
    for (int r = 0; r < N; ++r) {
        const int* row = &mat[static_cast<std::size_t>(r) * N];
        for (int c = 0; c < N; ++c) {
            sum += row[c]; // Sequential access -> hits L1 cache line (16 ints per 64B line!)
        }
    }
    return sum;
}

__attribute__((noinline)) uint64_t sum_col_major(const std::vector<int>& mat, int N) {
    uint64_t sum = 0;
    for (int c = 0; c < N; ++c) {
        for (int r = 0; r < N; ++r) {
            sum += mat[static_cast<std::size_t>(r) * N + c]; // Stride N*4 bytes -> cache misses!
        }
    }
    return sum;
}

// ============================================================================
// 2. Branch Prediction (Unsorted vs Sorted conditional loop)
// ============================================================================
__attribute__((noinline)) uint64_t conditional_sum(const std::vector<int>& data, int reps) {
    uint64_t sum = 0;
    for (int r = 0; r < reps; ++r) {
        for (int x : data) {
            if (x >= 128) {
                sum += x;
                // Prevent GCC -O2 from turning this into a branchless cmov so we
                // actually observe the CPU hardware branch predictor in action!
                asm volatile("" : "+r"(sum));
            }
        }
    }
    return sum;
}

// ============================================================================
// 3. False Sharing (2 threads writing same 64B cache line vs aligned lines)
// ============================================================================
struct PackedCounters {
    std::atomic<uint64_t> a{0};
    std::atomic<uint64_t> b{0}; // Same 64-byte cache line as 'a'!
};

struct AlignedCounters {
    alignas(64) std::atomic<uint64_t> a{0};
    alignas(64) std::atomic<uint64_t> b{0}; // Separate 64-byte cache lines!
};

template <typename Counters>
double run_false_sharing_bench(Counters& counters, uint64_t iters) {
    auto t0 = std::chrono::steady_clock::now();
    std::thread t1([&]() {
        for (uint64_t i = 0; i < iters; ++i) {
            counters.a.fetch_add(1, std::memory_order_relaxed);
        }
    });
    std::thread t2([&]() {
        for (uint64_t i = 0; i < iters; ++i) {
            counters.b.fetch_add(1, std::memory_order_relaxed);
        }
    });
    t1.join();
    t2.join();
    auto t1_end = std::chrono::steady_clock::now();
    return std::chrono::duration<double, std::milli>(t1_end - t0).count();
}

// ============================================================================
// 4. OS-Level CPU Utilization & Memory Working Set Monitor (Win32 API)
// ============================================================================
struct CpuSample {
    uint64_t sys_idle = 0, sys_kernel = 0, sys_user = 0;
    uint64_t proc_kernel = 0, proc_user = 0;
};

CpuSample capture_cpu_sample() {
    CpuSample s;
    FILETIME idle{}, kernel{}, user{};
    GetSystemTimes(&idle, &kernel, &user);
    s.sys_idle = filetime_to_u64(idle);
    s.sys_kernel = filetime_to_u64(kernel);
    s.sys_user = filetime_to_u64(user);

    FILETIME creation{}, exit_t{}, pkernel{}, puser{};
    GetProcessTimes(GetCurrentProcess(), &creation, &exit_t, &pkernel, &puser);
    s.proc_kernel = filetime_to_u64(pkernel);
    s.proc_user = filetime_to_u64(puser);
    return s;
}

void print_os_metrics(const CpuSample& prev, const CpuSample& curr, int step) {
    uint64_t idle_d = curr.sys_idle - prev.sys_idle;
    uint64_t total_sys = (curr.sys_kernel - prev.sys_kernel) + (curr.sys_user - prev.sys_user);
    double sys_cpu = (total_sys > 0) ? (100.0 * (1.0 - static_cast<double>(idle_d) / total_sys)) : 0.0;

    uint64_t proc_d = (curr.proc_kernel - prev.proc_kernel) + (curr.proc_user - prev.proc_user);
    double proc_cpu = (total_sys > 0) ? (100.0 * static_cast<double>(proc_d) / total_sys) : 0.0;

    PROCESS_MEMORY_COUNTERS_EX pmc{};
    pmc.cb = sizeof(pmc);
    GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc));
    double ram_mb = pmc.WorkingSetSize / (1024.0 * 1024.0);
    double peak_mb = pmc.PeakWorkingSetSize / (1024.0 * 1024.0);

    std::cout << "  [sample " << step << "] System CPU: " << std::setw(5) << sys_cpu
              << "% | Process CPU: " << std::setw(5) << proc_cpu
              << "% | WorkingSet: " << ram_mb << " MB (Peak: " << peak_mb << " MB)\n";
}

int main() {
    std::cout << "=== 02: CPU Utilization & Low-Level Profiling Lab ===\n";
    std::cout << "Hardware threads: " << std::thread::hardware_concurrency() << "\n\n";
    std::cout << std::fixed << std::setprecision(2);

    // 1. Cache Locality
    constexpr int N = 2048; // 2048 * 2048 * 4 bytes = 16 MB
    std::vector<int> matrix(static_cast<std::size_t>(N) * N, 1);
    std::cout << "[1] Cache Locality (2048x2048 matrix = 16 MB)\n";
    auto c0 = std::chrono::steady_clock::now();
    uint64_t row_sum = sum_row_major(matrix, N);
    auto c1 = std::chrono::steady_clock::now();
    uint64_t col_sum = sum_col_major(matrix, N);
    auto c2 = std::chrono::steady_clock::now();
    do_not_optimize(row_sum);
    do_not_optimize(col_sum);

    double row_ms = std::chrono::duration<double, std::milli>(c1 - c0).count();
    double col_ms = std::chrono::duration<double, std::milli>(c2 - c1).count();
    std::cout << "  Row-major (cache-friendly) : " << row_ms << " ms\n";
    std::cout << "  Col-major (cache misses)   : " << col_ms << " ms ("
              << (col_ms / (row_ms > 0.001 ? row_ms : 0.001)) << "x slower)\n\n";

    // 2. Branch Prediction
    constexpr int M = 32768;
    constexpr int REPS = 250;
    std::vector<int> data(M);
    std::mt19937 rng(42);
    std::uniform_int_distribution<int> dist(0, 255);
    for (int& x : data) x = dist(rng);

    std::cout << "[2] Branch Prediction (32,768 elements x " << REPS << " reps)\n";
    auto b0 = std::chrono::steady_clock::now();
    uint64_t unsorted_sum = conditional_sum(data, REPS);
    auto b1 = std::chrono::steady_clock::now();
    std::sort(data.begin(), data.end());
    auto b2 = std::chrono::steady_clock::now();
    uint64_t sorted_sum = conditional_sum(data, REPS);
    auto b3 = std::chrono::steady_clock::now();
    do_not_optimize(unsorted_sum);
    do_not_optimize(sorted_sum);

    double unsorted_ms = std::chrono::duration<double, std::milli>(b1 - b0).count();
    double sorted_ms = std::chrono::duration<double, std::milli>(b3 - b2).count();
    std::cout << "  Unsorted (unpredictable)   : " << unsorted_ms << " ms\n";
    std::cout << "  Sorted   (predictable)     : " << sorted_ms << " ms ("
              << (unsorted_ms / (sorted_ms > 0.001 ? sorted_ms : 0.001)) << "x faster after sort!)\n\n";

    // 3. False Sharing
    constexpr uint64_t ITERS = 8000000;
    PackedCounters packed;
    AlignedCounters aligned;
    std::cout << "[3] False Sharing (" << ITERS << " atomic increments per thread)\n";
    std::cout << "  sizeof(PackedCounters)  = " << sizeof(PackedCounters) << " bytes (same cache line)\n";
    std::cout << "  sizeof(AlignedCounters) = " << sizeof(AlignedCounters) << " bytes (isolated 64B lines)\n";
    double packed_ms = run_false_sharing_bench(packed, ITERS);
    double aligned_ms = run_false_sharing_bench(aligned, ITERS);
    std::cout << "  Packed  (false sharing)    : " << packed_ms << " ms\n";
    std::cout << "  Aligned (alignas(64))      : " << aligned_ms << " ms ("
              << (packed_ms / (aligned_ms > 0.001 ? aligned_ms : 0.001)) << "x speedup!)\n\n";

    // 4. OS CPU Utilization & RAM monitor
    std::cout << "[4] Live OS CPU Utilization & RAM Monitor (Win32 GetSystemTimes / GetProcessMemoryInfo)\n";
    CpuSample prev = capture_cpu_sample();
    for (int i = 1; i <= 3; ++i) {
        // Burn a tiny bit of CPU on sample 2 so process CPU spikes visibly
        if (i == 2) {
            volatile double sink = 0.0;
            for (int k = 0; k < 25000000; ++k) sink += 1.0 / (k + 1.0);
            do_not_optimize(sink);
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
        }
        CpuSample curr = capture_cpu_sample();
        print_os_metrics(prev, curr, i);
        prev = curr;
    }

    std::cout << "\nTip: build with 'mingw32-make profile_cpu' and analyze with gprof!\n";
    return 0;
}
