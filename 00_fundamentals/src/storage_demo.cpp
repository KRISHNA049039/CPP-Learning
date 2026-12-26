#include "storage_demo.hpp"

#include <chrono>
#include <iostream>
#include <mutex>
#include <thread>
#include <vector>

// External linkage definition (visible to any .cpp that declares extern int g_shared_counter;)
int g_shared_counter = 100;

// Internal linkage: visible ONLY inside this translation unit (.cpp)
// Modern C++ prefers anonymous namespace over file-scope 'static'.
namespace {
int g_file_private_secret = 42;
std::mutex g_print_mutex;
} // namespace

int read_file_private_secret() {
    return g_file_private_secret;
}

int next_sequence_id() {
    // Static local variable: allocated in .bss/.data, initialized ONCE (thread-safe since C++11)
    static int counter = 0;
    return ++counter;
}

// Each thread receives its own completely independent copy in TLS
thread_local int t_worker_value = 0;

void run_thread_local_demo() {
    std::vector<std::thread> threads;
    for (int i = 1; i <= 3; ++i) {
        threads.emplace_back([i]() {
            t_worker_value = i * 10;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            t_worker_value += i;
            std::lock_guard<std::mutex> lock(g_print_mutex);
            std::cout << "  Thread #" << i << " thread_local value = " << t_worker_value
                      << " (addr = " << &t_worker_value << ")\n";
        });
    }
    for (auto& t : threads) {
        t.join();
    }
}

ReadCounter::ReadCounter(int value) : value_(value) {}

int ReadCounter::get() const {
    ++reads_; // Legal ONLY because reads_ is declared 'mutable'
    return value_;
}

int ReadCounter::read_count() const {
    return reads_;
}
