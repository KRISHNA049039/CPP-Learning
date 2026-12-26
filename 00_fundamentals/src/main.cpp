#include "shapes.hpp"
#include "storage_demo.hpp"

#include <cstring>
#include <iomanip>
#include <iostream>
#include <memory>
#include <utility>
#include <vector>

// Rule of 5 demo: logs every construction, copy, move, and destruction
class TracedBuffer {
public:
    explicit TracedBuffer(std::size_t size = 0)
        : size_(size), data_(size ? new int[size]() : nullptr) {
        std::cout << "  [ctor]       size=" << size_ << " ptr=" << data_ << "\n";
    }

    // 1. Destructor
    ~TracedBuffer() {
        std::cout << "  [dtor]       size=" << size_ << " ptr=" << data_ << "\n";
        delete[] data_;
    }

    // 2. Copy constructor (deep copy)
    TracedBuffer(const TracedBuffer& other)
        : size_(other.size_), data_(other.size_ ? new int[other.size_] : nullptr) {
        if (data_) {
            std::memcpy(data_, other.data_, size_ * sizeof(int));
        }
        std::cout << "  [copy ctor]  DEEP COPY size=" << size_
                  << " from=" << other.data_ << " to=" << data_ << "\n";
    }

    // 3. Copy assignment
    TracedBuffer& operator=(const TracedBuffer& other) {
        if (this != &other) {
            TracedBuffer tmp(other);
            std::swap(size_, tmp.size_);
            std::swap(data_, tmp.data_);
            std::cout << "  [copy =]     copy-and-swap complete\n";
        }
        return *this;
    }

    // 4. Move constructor (O(1) pointer steal, marked noexcept!)
    TracedBuffer(TracedBuffer&& other) noexcept
        : size_(other.size_), data_(other.data_) {
        other.size_ = 0;
        other.data_ = nullptr;
        std::cout << "  [move ctor]  STOLE ptr=" << data_ << " (no allocation!)\n";
    }

    // 5. Move assignment
    TracedBuffer& operator=(TracedBuffer&& other) noexcept {
        if (this != &other) {
            delete[] data_;
            size_ = other.size_;
            data_ = other.data_;
            other.size_ = 0;
            other.data_ = nullptr;
            std::cout << "  [move =]     STOLE ptr=" << data_ << "\n";
        }
        return *this;
    }

    std::size_t size() const { return size_; }

private:
    std::size_t size_;
    int* data_;
};

// Non-virtual struct for sizeof comparison against polymorphic Shape
struct PlainDouble {
    double value;
};

int main() {
    std::cout << "=== 00: C++ Fundamentals (Headers, Static Lib, Storage Classes, OOP) ===\n\n";

    // 1. Storage Classes
    std::cout << "[1] Storage Classes\n";
    std::cout << "  extern g_shared_counter = " << g_shared_counter << "\n";
    g_shared_counter += 23;
    std::cout << "  after update            = " << g_shared_counter << "\n";
    std::cout << "  file-private secret     = " << read_file_private_secret() << "\n";
    std::cout << "  static local next_id()  = " << next_sequence_id() << ", "
              << next_sequence_id() << ", " << next_sequence_id() << "\n";

    const ReadCounter rc(99);
    std::cout << "  mutable in const obj    = value " << rc.get() << " & " << rc.get()
              << " (read_count=" << rc.read_count() << ")\n";
    run_thread_local_demo();
    std::cout << "\n";

    // 2. OOP, Static Library (libshapes.a), Polymorphism & Vtable Cost
    std::cout << "[2] OOP, Polymorphism & Vtable Internals (linked from libshapes.a)\n";
    {
        std::vector<std::unique_ptr<Shape>> shapes;
        shapes.push_back(std::make_unique<Circle>(3.0));
        shapes.push_back(std::make_unique<Rectangle>(4.0, 5.0));

        std::cout << "  Active Shape instances (static member): " << Shape::active_count() << "\n";
        for (const auto& s : shapes) {
            // Virtual call dispatched through object's hidden vptr -> vtable
            void* vptr = *reinterpret_cast<void* const*>(s.get());
            std::cout << "  " << std::setw(10) << std::left << s->name()
                      << " area=" << std::fixed << std::setprecision(2) << s->area()
                      << "  vptr=" << vptr << "\n";
        }
        std::cout << "  extern \"C\" circle area(3.0) = " << shapes_compute_circle_area(3.0) << "\n";
    }
    std::cout << "  After scope exit, active Shapes = " << Shape::active_count()
              << " (RAII + virtual ~Shape!)\n";
    std::cout << "  sizeof(PlainDouble) = " << sizeof(PlainDouble) << " bytes\n";
    std::cout << "  sizeof(Circle)      = " << sizeof(Circle)
              << " bytes (+8 bytes for hidden vptr!)\n\n";

    // 3. Rule of 5: Copy vs Move Semantics
    std::cout << "[3] Rule of 5 (Copy vs Move Semantics Live Trace)\n";
    {
        TracedBuffer a(1024);
        TracedBuffer b = a;              // deep copy
        TracedBuffer c = std::move(a);   // O(1) move
        std::cout << "  After move: a.size()=" << a.size() << ", c.size()=" << c.size() << "\n";
        (void)b;
    }

    std::cout << "\nTip: run 'nm -C build/libshapes.a' and 'size bin/00_fundamentals.exe'!\n";
    return 0;
}
