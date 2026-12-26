# OOP, RAII & Modern C++ Internals

C++ OOP gives you high-level abstractions with **zero runtime cost** when you don't use dynamic dispatch — and predictable, transparent cost when you do.

---

## 1. The 4 Pillars of OOP in C++

1. **Encapsulation:** Bundle data + invariants in a class (`private` data, `public` methods). Keep invariants impossible to violate!
2. **Abstraction:** Expose clean interfaces (pure virtual base classes or concepts/templates) while hiding representation details.
3. **Inheritance:** Model genuine *"is-a"* relationships (`class Circle : public Shape`). Prefer **composition** (*"has-a"*) whenever possible to avoid brittle hierarchies.
4. **Polymorphism:**
   - **Compile-time (static):** Function overloading, templates, `constexpr`, concepts (zero overhead, inlined!).
   - **Runtime (dynamic):** `virtual` functions resolved at runtime via the **vtable**.

---

## 2. How `virtual` Functions Actually Work (vtable & vptr)

When a class has at least one `virtual` function:
1. The compiler creates **one static vtable** (array of function pointers) per class in `.rodata`.
2. Every object of that class gets a hidden **8-byte `vptr`** pointing to its class's vtable (usually at offset 0 of the object!).
3. Calling `shape->area()` compiles to roughly:
   ```text
   vtable = *(shape->vptr);
   fn     = vtable[AREA_SLOT];
   return fn(shape);
   ```

```text
  Circle object (heap/stack)        Circle vtable (.rodata)
 ┌──────────────────────────┐      ┌──────────────────────────┐
 │ vptr  ───────────────────┼─────►│ [0] ~Circle()            │
 │ double radius_ = 5.0     │      │ [1] Circle::area()       │
 └──────────────────────────┘      │ [2] Circle::name()       │
                                   └──────────────────────────┘
```

### The Virtual Destructor Rule (Critical!)
Whenever a class is meant to be inherited from and deleted through a base pointer:
```cpp
class Shape {
public:
    virtual ~Shape() = default; // WITHOUT this, deleting a derived object via Shape* is UB / leaks!
    virtual double area() const = 0;
};
```

---

## 3. RAII (Resource Acquisition Is Initialization)

**The single most important idiom in C++:**
Tie every resource (heap memory, file handle, TCP socket, mutex lock, console mode) to an object's **lifetime**:
- Acquire in the **constructor**.
- Release in the **destructor**.
- Even if an exception is thrown or you return early, the destructor **always** runs automatically when the object leaves scope.

Examples in this repo:
- `TcpSocket` in `03_networking_http_sse` closes its `SOCKET` handle automatically.
- `ConsoleGuard` in `06_snake_game` restores cursor visibility & colors on exit.
- `std::lock_guard<std::mutex>` unlocks a mutex automatically.

---

## 4. The Rule of 0 / 3 / 5 & Move Semantics

C++ gives every class up to 6 special member functions:
1. Destructor `~T()`
2. Copy constructor `T(const T&)`
3. Copy assignment `T& operator=(const T&)`
4. Move constructor `T(T&&) noexcept`
5. Move assignment `T& operator=(T&&) noexcept`
6. Default constructor `T()`

- **Rule of 0 (Best!):** If your class only holds RAII members (`std::vector`, `std::string`, `std::unique_ptr`), define **none** of them — the compiler generates correct, optimal versions automatically.
- **Rule of 3:** If you manually manage a resource and define a custom destructor, copy constructor, or copy assignment, define all three.
- **Rule of 5:** In modern C++, also define **move constructor** and **move assignment** (marked `noexcept` so `std::vector` uses move instead of copy when resizing!) to *steal* internal pointers in O(1) instead of deep-copying megabytes.

Run `.\bin\00_fundamentals.exe` to watch a live trace of:
- Construction
- Deep copy (allocating a new buffer)
- O(1) move (stealing the pointer and nulling the source!)
- Destruction

---

## 5. Templates vs Virtual Functions

| Use `virtual` (runtime) when... | Use Templates (compile-time) when... |
|----------------------------------|--------------------------------------|
| Types are unknown until runtime (e.g., heterogeneous `vector<unique_ptr<Shape>>`) | Types are known at compile time |
| Plugin / ABI boundaries | Hot inner loops (zero indirection, full inlining & SIMD!) |
| Minimizing binary code size | Generic containers & math (`std::vector<T>`, `RDD<T>`) |
