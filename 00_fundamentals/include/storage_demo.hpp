#pragma once

// External linkage: declared here, defined ONCE in storage_demo.cpp
extern int g_shared_counter;

// Local static variable persists across function calls
int next_sequence_id();

// Demonstrates file-private (internal linkage) helper access
int read_file_private_secret();

// Demonstrates thread_local storage (each thread gets its own copy)
void run_thread_local_demo();

// Demonstrates mutable member modified inside a const method
class ReadCounter {
public:
    explicit ReadCounter(int value);
    int get() const;      // const method that still increments mutable reads_
    int read_count() const;

private:
    int value_;
    mutable int reads_ = 0;
};
