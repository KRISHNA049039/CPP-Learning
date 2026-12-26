# Complete Step-by-Step Code Walkthrough: CMake to Every App

This master guide walks through **every concept and every file in this repository**, line by line — starting with **CMake**, then moving through all 7 runnable C++20 applications.

## Interactive Architecture Diagrams (`.drawio`)

All diagrams are provided as **native draw.io XML files** (open them in [app.diagrams.net](https://app.diagrams.net/) or the VS Code *Draw.io Integration* extension):

| Diagram File | What It Visualizes |
|--------------|--------------------|
| [01_cmake_build_pipeline.drawio](diagrams/01_cmake_build_pipeline.drawio) | CMake meta-build flow, GCC 4-stage pipeline, full target dependency graph, visibility rules (`PRIVATE`/`PUBLIC`/`INTERFACE`) |
| [02_memory_oop_vtable.drawio](diagrams/02_memory_oop_vtable.drawio) | Process memory segments, `BadLayout` vs `GoodLayout` padding, OOP `vptr` → `.rodata` vtable dispatch, Arena bump allocator |
| [03_cpu_cache_http_sse.drawio](diagrams/03_cpu_cache_http_sse.drawio) | 64-byte L1 cache lines (row vs col major), false sharing (`alignas(64)`), HTTP/1.1 + SSE `EventSource` sequence flow |
| [04_pandas_spark_snake.drawio](diagrams/04_pandas_spark_snake.drawio) | Columnar DataFrame + null bitmap, Mini-Spark TCP Map → Hash Shuffle → Reduce DAG, Snake fixed-timestep loop |

---

## Part 0 — Understanding CMake (Line-by-Line Walkthrough of `CMakeLists.txt`)

> **Diagram:** Open [01_cmake_build_pipeline.drawio](diagrams/01_cmake_build_pipeline.drawio)

### Why CMake Exists
- **`g++` commands** compile one file at a time.
- **`Makefile` (`mingw32-make`)** automates those commands, *but* Makefile syntax differs across Windows/Linux/macOS and compilers (GCC vs MSVC).
- **CMake is a meta-build system:** you describe *what* targets exist and *how* they depend on each other once in [CMakeLists.txt](../CMakeLists.txt), and CMake **generates** native build files (`Makefile`, `build.ninja`, Visual Studio `.sln`, Xcode).

```mermaid
flowchart LR
    A["CMakeLists.txt"] --> B["cmake -S . -B build -G Ninja"]
    B --> C["build.ninja / Makefile"]
    C --> D["cmake --build build"]
    D --> E["Preprocess -> Compile -> Assemble -> Link"]
    E --> F["bin/*.exe & lib/*.a"]
```

### Installing & Running CMake (Optional)
Your system currently uses [Makefile](../Makefile) with `mingw32-make`. Whenever you want to try CMake directly:
```powershell
C:\msys64\usr\bin\pacman.exe -S mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja
cmake -S . -B cmake_build -G Ninja
cmake --build cmake_build
```
*(Notice **out-of-source build**: all generated files live in `cmake_build/`, keeping source folders clean!)*

### Line-by-Line Breakdown of [CMakeLists.txt](../CMakeLists.txt)

| Lines | Code | Why It Works |
|-------|------|--------------|
| 1–7 | `cmake_minimum_required(VERSION 3.20)` & `project(...)` | Declares minimum CMake version (enables modern target-based syntax) and project metadata (`LANGUAGES CXX`). |
| 12–14 | `set(CMAKE_CXX_STANDARD 20)` / `REQUIRED ON` / `EXTENSIONS OFF` | Enforces strict ISO C++20 (`-std=c++20` instead of GNU extensions `-std=gnu++20`). |
| 17–18 | `CMAKE_RUNTIME_OUTPUT_DIRECTORY` / `ARCHIVE_OUTPUT_DIRECTORY` | Places all `.exe` files in `build/bin/` and all `.a` static libraries in `build/lib/`. |
| 21 | `option(ENABLE_GPROF ... OFF)` | Creates a toggleable flag (`-DENABLE_GPROF=ON`) to instrument `02_cpu_profiling` with `-pg`. |
| 24–28 | `if(MSVC) add_compile_options(/W4) else() ...` | Cross-platform strict compiler warnings (`/W4` on MSVC, `-Wall -Wextra -Wpedantic` on GCC/Clang). |
| 31 | `find_package(Threads REQUIRED)` | Locates OS threading library (`winpthread` on MinGW, `pthread` on Linux) and exports imported target `Threads::Threads`. |
| 36–41 | `add_library(shapes STATIC ...)` + `target_include_directories(shapes PUBLIC ...)` | Compiles `shapes.cpp` into `libshapes.a`. `PUBLIC` means **both** `shapes` itself and any target linking `shapes` automatically get `-I00_fundamentals/include`. |
| 43–49 | `add_executable(00_fundamentals ...)` + `target_link_libraries(... PRIVATE shapes Threads::Threads)` | Links `main.cpp` + `storage_demo.cpp` against `libshapes.a` and threads. `PRIVATE` prevents leaking transitive deps unnecessarily. |
| 54–62 | `01_memory_internals` | Links `dbghelp` only `if(WIN32)` and adds `-g -O1` for clean debug symbols + realistic memory layout. |
| 67–78 | `02_cpu_profiling` | Links `psapi` for `GetProcessMemoryInfo`; if `ENABLE_GPROF` is `ON`, adds `-pg` to **both** compile and link steps. |
| 83–89 | `03_web_sse_server` | Links `ws2_32` (Winsock2 TCP/IP), `psapi`, and `Threads::Threads`. |
| 94–104 | `minipandas` + `04_mini_pandas` | Same clean static-library pattern as `shapes`: builds `libminipandas.a` and links it into the demo executable. |
| 109–115 | `05_mini_spark` | Links `ws2_32` + `Threads::Threads` for TCP Driver/Worker cluster. |
| 120–122 | `06_snake_game` | Pure Win32 Console API — zero extra link libraries! |

### CMake vs Makefile Side-by-Side
| Concept | `Makefile` (Manual) | `CMakeLists.txt` (Modern Target-Based) |
|---------|---------------------|----------------------------------------|
| Static library | `ar rcs build/libshapes.a build/shapes.o` | `add_library(shapes STATIC ...)` |
| Header path | `-I04_mini_pandas/include` | `target_include_directories(minipandas PUBLIC ...)` |
| Linking | `-Lbuild -lminipandas` (order matters!) | `target_link_libraries(04_mini_pandas PRIVATE minipandas)` |
| Incremental rebuild | Manual file deps | Automatic header dependency scanning |

---

## Part 1 — `00_fundamentals`: Headers, Static Libs, Storage Classes, OOP & Rule of 5

> **Diagram:** Open [02_memory_oop_vtable.drawio](diagrams/02_memory_oop_vtable.drawio)

### Files & Roles
- [shapes.hpp](../00_fundamentals/include/shapes.hpp) (46 lines) — Interface declarations (contract)
- [shapes.cpp](../00_fundamentals/src/shapes.cpp) (31 lines) — Implementation compiled into `build/libshapes.a`
- [storage_demo.hpp](../00_fundamentals/include/storage_demo.hpp) (25 lines) & [storage_demo.cpp](../00_fundamentals/src/storage_demo.cpp) (58 lines) — Storage classes & linkage
- [main.cpp](../00_fundamentals/src/main.cpp) (132 lines) — Driver + `TracedBuffer` Rule-of-5 demo

### Step-by-Step Code Walkthrough
1. **Include guard (`shapes.hpp:1`):** `#pragma once` prevents duplicate class definitions if multiple files `#include "shapes.hpp"`.
2. **Abstract base class & virtual destructor (`shapes.hpp:7-20`):**
   - `virtual ~Shape();` ensures deleting a `Circle` through a `Shape*` calls `~Circle()` **first**, then `~Shape()`.
   - `= 0` makes `area()` and `name()` **pure virtual**, so `Shape` cannot be instantiated directly.
   - `static int active_count_;` is *declared* in the class header and *defined once* in `shapes.cpp:6` (satisfies One Definition Rule!).
3. **`extern "C"` boundary (`shapes.hpp:46`, `shapes.cpp:29-31`):** Disables C++ name mangling so C, Python `ctypes`, or Rust can resolve symbol `shapes_compute_circle_area` directly.
4. **Storage classes (`storage_demo.cpp`):**
   - **External linkage (`line 9`):** `int g_shared_counter = 100;` matches `extern int g_shared_counter;` in the header so `main.cpp` reads and modifies the same global variable in `.data`.
   - **Internal linkage (`lines 13-16`):** Anonymous `namespace {}` hides `g_file_private_secret` and `g_print_mutex` inside `storage_demo.cpp` only (no linker collisions with other `.cpp` files!).
   - **Static local (`lines 22-26`):** `static int counter = 0;` persists across calls and is initialized thread-safely once in `.bss`.
   - **Thread-local (`line 29`):** `thread_local int t_worker_value = 0;` gives each `std::thread` its own private address (you literally see 3 different hex addresses printed!).
   - **`mutable` (`storage_demo.hpp:23`, `storage_demo.cpp:50-53`):** Allows `get() const` to increment `reads_` even on a `const ReadCounter` object.
5. **Inspecting the hidden `vptr` (`main.cpp:96-112`):**
   - `*reinterpret_cast<void* const*>(s.get())` reads the first 8 bytes of the `Circle` / `Rectangle` object — its hidden pointer to the class's vtable in `.rodata`!
   - `sizeof(PlainDouble) == 8`, whereas `sizeof(Circle) == 16` (+8 bytes strictly for the `vptr`).
6. **Rule of 5 live trace (`main.cpp:11-71`):**
   - `TracedBuffer b = a;` triggers `[copy ctor]` → allocates a brand-new heap buffer and `memcpy`s bytes.
   - `TracedBuffer c = std::move(a);` triggers `[move ctor]` (`noexcept`!) → **steals the pointer** in O(1) and sets `a.data_ = nullptr`, so `a`'s destructor safely does `delete[] nullptr`.

---

## Part 2 — `01_memory_internals`: Segments, Padding, Leak Detector, Arena & Minidumps

> **Diagram:** Open [02_memory_oop_vtable.drawio](diagrams/02_memory_oop_vtable.drawio)

### Step-by-Step Walkthrough of [01_memory_internals/src/main.cpp](../01_memory_internals/src/main.cpp) (393 lines)
1. **Recursion-free global `operator new`/`delete` tracker (`lines 20-163`):**
   - Uses a fixed-size `AllocRecord slots[4096]` zero-initialized in `.bss` — **zero heap allocations inside the tracker**, avoiding infinite recursion and static-init order bugs!
   - `thread_local bool g_in_hook` guards against re-entrancy (`EnterCriticalSection` / `std::cout`).
   - Overloads global `operator new`, `new[]`, `delete`, `delete[]`, and C++14 sized `delete(ptr, size)`.
   - On `main.cpp:355`: `asm volatile("" : "+r"(intentional_leak) : : "memory");` prevents GCC's `-O1` allocation-elision optimizer from optimizing away the `new[]`/`delete[]` pair so the leak detector genuinely catches the **128-byte leak**!
2. **Segment addresses & stack direction (`lines 168-190`):**
   - Prints live addresses of `.text`, `.rodata`, `.data`, `.bss`, `TLS`, `Heap`, and `Stack`.
   - `__declspec(noinline) show_stack_growth()` recurses 3 times — every call shifts the local address by **`-96 bytes`**, proving the x86-64 stack grows **downward**.
3. **Struct alignment & padding (`lines 195-205`):**
   - `BadLayout {char, double, char}` → `24 bytes` (offsets `0, 8, 16`).
   - `GoodLayout {double, char, char}` → `16 bytes` (offsets `0, 8, 9`) — saving **33% RAM** just by ordering fields largest-to-smallest!
4. **Hex memory dumper (`lines 210-231`):**
   - Prints 16-byte rows with hex + ASCII.
   - `magic = 0x12345678` prints as `78 56 34 12` — visually proving x86-64 is **little-endian**!
5. **Arena (Bump) Allocator (`lines 236-260`):**
   - Pre-allocates one slab via `std::malloc(capacity)`.
   - `alloc()` aligns `offset_` with bitmask `(offset_ + (align - 1)) & ~(align - 1)` and bumps the integer pointer.
   - `reset()` frees **all 200,000 objects in O(1)** (`offset_ = 0`) → **1.11 ms vs 234.81 ms** (~211× faster than heap `new`/`delete`!).
6. **Windows Crash Minidump (`lines 265-293`):**
   - Registers `SetUnhandledExceptionFilter(write_crash_minidump)`.
   - When run with `--crash-dump`, `trigger_controlled_crash()` dereferences `nullptr`, writing `crash_dump.dmp` via `MiniDumpWriteDump` and printing the exact `addr2line` command to resolve the faulting `RIP` instruction pointer!

---

## Part 3 — `02_cpu_profiling`: Cache Lines, Branch Prediction, False Sharing & OS CPU%

> **Diagram:** Open [03_cpu_cache_http_sse.drawio](diagrams/03_cpu_cache_http_sse.drawio)

### Step-by-Step Walkthrough of [02_cpu_profiling/src/main.cpp](../02_cpu_profiling/src/main.cpp) (220 lines)
1. **Compiler optimization barrier (`lines 15-18`):**
   - `do_not_optimize(value)` uses empty inline assembly `asm volatile("" : : "r,m"(value) : "memory")` so GCC `-O2` cannot delete benchmark loops whose result isn't printed.
2. **Cache locality (`lines 27-46`):**
   - 2048×2048 `int` matrix = 16 MB (exceeds L1/L2 cache).
   - **Row-major** scans sequentially → 16 ints fit per 64-byte cache line (**1.11 ms**).
   - **Col-major** jumps 8 KB (`2048 × 4 bytes`) every iteration → cache miss almost every load (**41.76 ms**, **37.66× slower**!).
3. **Branch prediction (`lines 51-64`):**
   - `asm volatile("" : "+r"(sum));` inside `if (x >= 128)` forces GCC to emit a **real conditional branch** instead of a branchless `cmov` instruction (cool compiler lesson: without it, `-O2` makes unsorted & sorted nearly equal!).
   - With a real branch: unsorted data mispredicts ~50% of the time (**42.70 ms**), while sorted data predicts ~99.9% (**2.75 ms**, **15.52× faster**!).
4. **False sharing (`lines 69-97`):**
   - `PackedCounters` puts two `std::atomic<uint64_t>` side by side (16 bytes total) — both cores constantly fight for exclusive ownership of the **same 64-byte cache line** (**133.21 ms**).
   - `AlignedCounters` uses `alignas(64)` so each counter lives on its **own cache line** (128 bytes total) → **44.89 ms** (**2.97× faster**!).
5. **Real Windows CPU & RAM monitor (`lines 102-135`):**
   - Calls `GetSystemTimes()` (idle/kernel/user 100-ns `FILETIME` ticks) and computes `CPU% = 100 × (1 − Δidle / Δtotal)`.
   - Calls `GetProcessTimes()` for process-only CPU% and `GetProcessMemoryInfo()` (`psapi`) for physical `WorkingSetSize` and `PeakWorkingSetSize`.

---

## Part 4 — `03_networking_http_sse`: Winsock2 HTTP/1.1 Web Server & Live SSE

> **Diagram:** Open [03_cpu_cache_http_sse.drawio](diagrams/03_cpu_cache_http_sse.drawio)

### Step-by-Step Walkthrough of [03_networking_http_sse/src/main.cpp](../03_networking_http_sse/src/main.cpp) (383 lines)
1. **RAII networking wrappers (`lines 23-71`):**
   - `WinsockGuard` calls `WSAStartup(2, 2)` in its constructor and `WSACleanup()` in its destructor.
   - `TcpSocket` is **move-only** (deletes copy ctor/assignment, implements move ctor/assignment) so a `SOCKET` handle is guaranteed to be closed exactly once by `closesocket()`.
2. **Handling partial TCP sends (`lines 73-82`):**
   - TCP is a byte stream — `send()` is allowed to transmit fewer bytes than requested. `send_all()` loops until `sent_total == data.size()`.
3. **Thread-safe live metrics sampler (`lines 99-152`):**
   - Uses `std::mutex` to protect `prev_idle_` / `prev_total_` delta state across concurrent HTTP/SSE client threads.
   - Serializes `{cpu, ram_mb, sse_clients, requests, uptime_sec}` to JSON.
4. **Graceful Ctrl+C shutdown (`lines 156-166`):**
   - `SetConsoleCtrlHandler` sets `g_running = false` and closes the listening socket, immediately unblocking `accept()`.
5. **Embedded live dashboard (`lines 169-243`):**
   - Raw string literal `R"HTML(...)HTML"` served at `/`. JavaScript opens `new EventSource('/events')`, updates cards, and draws a live `<canvas>` CPU sparkline!
6. **HTTP/1.1 request routing (`lines 257-325`):**
   - Parses `method path version` from the first request line via `std::istringstream`.
   - Routes `/`, `/api/metrics`, `/echo` (dumps raw HTTP wire headers!), and `/events`.
   - **SSE wire format (`lines 295-320`):**
     - Headers: `Content-Type: text/event-stream`, `Cache-Control: no-cache`, `Connection: keep-alive`.
     - Each pushed message is terminated by a **blank line (`\n\n`)**:
       ```text
       id: 1
       event: metrics
       data: {"cpu":38.27,"ram_mb":5.97,"sse_clients":1,"requests":3,"uptime_sec":0}

       ```
     - When the browser tab closes, `send_all()` returns `false`, the loop breaks, `g_sse_clients` decrements, and `TcpSocket`'s destructor automatically closes the socket!
7. **Accept loop (`lines 327-382`):**
   - `socket()` → `setsockopt(SO_REUSEADDR)` → `bind(127.0.0.1:8080)` → `listen()` → `accept()` → spawns detached `std::thread(handle_client, std::move(client))`.

---

## Part 5 — `04_mini_pandas`: Columnar DataFrame Static Library

> **Diagram:** Open [04_pandas_spark_snake.drawio](diagrams/04_pandas_spark_snake.drawio)

### Files & Roles
- [dataframe.hpp](../04_mini_pandas/include/dataframe.hpp) (60 lines) — Public library API
- [dataframe.cpp](../04_mini_pandas/src/dataframe.cpp) (436 lines) — Compiled into static library `build/libminipandas.a`
- [main.cpp](../04_mini_pandas/src/main.cpp) (51 lines) — Consumer app linked with `-lminipandas`

### Step-by-Step Walkthrough
1. **Columnar memory layout + null bitmap (`dataframe.hpp:15-27`):**
   - Stores each column as a contiguous typed vector (`i64`, `f64`, or `str`) plus a separate `std::vector<uint8_t> valid` validity bitmap (`1` = present, `0` = `NaN`/null).
   - Identical core idea to **Apache Arrow / Polars / DuckDB**: aggregating `salary` reads only contiguous `int64_t` values sequentially in L1 cache!
2. **CSV parsing & automatic type inference (`dataframe.cpp:89-169`):**
   - Handles quoted fields (`in_quotes` flag) and trims whitespace.
   - Scans each column to infer `Int64`, fallback `Double`, fallback `String`, marking empty/`NaN`/`null` cells with `valid[r] = 0`.
3. **Summary statistics (`dataframe.cpp:232-279`):**
   - `describe()` skips nulls and computes sample count, null count, mean, sample standard deviation (`n - 1`), min, and max.
4. **Functional row transforms (`dataframe.cpp:281-355`):**
   - `take_rows(indices)` is the single shared gathering helper powering `filter()` and `sort_by()`.
   - `sort_by()` uses `std::stable_sort` over an index permutation vector (keeps nulls at the end!).
   - `with_computed_double()` accepts any lambda `fn(df, row) -> double` (returning `NaN` marks the cell null in `valid`).
5. **Group-By aggregation (`dataframe.cpp:357-419`):**
   - Accumulates `{count, sum, min, max}` per key in `std::map<std::string, Acc>` (sorted output keys!) and produces a brand-new 2-column `DataFrame`.

---

## Part 6 — `05_mini_spark`: Distributed RDD Engine Over TCP Sockets

> **Diagram:** Open [04_pandas_spark_snake.drawio](diagrams/04_pandas_spark_snake.drawio)

### Step-by-Step Walkthrough of [05_mini_spark/src/main.cpp](../05_mini_spark/src/main.cpp) (390 lines)
1. **Length-prefixed TCP RPC framing (`lines 51-82`):**
   - Because TCP has no built-in message boundaries, every RPC message is framed as `[4-byte big-endian uint32 length][UTF-8 payload bytes]` using `htonl()` / `ntohl()`.
   - `send_exact()` / `recv_exact()` loop until the exact byte count is transferred.
2. **Worker node (`lines 92-151`):**
   - Listens on a TCP port (`--mode=worker --port=9101`) and handles 3 commands:
     - **`MAP`**: tokenizes lines, normalizes words, filters words shorter than 3 chars, and runs a **map-side combiner** (`unordered_map<string,int>`) to shrink network traffic before shuffle!
     - **`REDUCE`**: sums all shuffled `(key, partial_count)` pairs sent to this reducer partition.
     - **`SHUTDOWN`**: replies `BYE` and exits cleanly.
3. **Lazy `RDD<T>` DAG lineage (`lines 176-197`):**
   - Stores a `lineage_` vector recording every transformation (`parallelize() -> filter_nonempty -> ...`) so you see how Spark tracks execution graphs before calling an action (`collect()`).
4. **Driver 4-stage execution (`lines 202-304`):**
   - **Stage 1 (Partition):** round-robins lines across `N` workers (`partitions[i % num_w]`).
   - **Stage 2 (Parallel MAP):** spawns one thread per worker sending `MAP` RPCs over TCP concurrently.
   - **Stage 3 (Hash SHUFFLE):** routes every emitted `(key, count)` pair to `bucket = std::hash<std::string>{}(key) % num_w` — guaranteeing **all occurrences of the same word always land on the same reducer!**
   - **Stage 4 (Parallel REDUCE + Collect):** sends `REDUCE` RPCs concurrently, merges final results, sorts descending, and prints Top-10 words.
5. **Dual execution modes (`lines 317-350`):**
   - `--mode=local` spawns 2 real loopback TCP worker threads and runs the exact same network RPC protocol in one command.
   - `--mode=worker` + `--mode=driver --workers=...` lets you run a real multi-process cluster across 3 terminals (or across machines on a LAN!).

---

## Part 7 — `06_snake_game`: OOP Terminal Game & Fixed-Timestep Loop

> **Diagram:** Open [04_pandas_spark_snake.drawio](diagrams/04_pandas_spark_snake.drawio)

### Step-by-Step Walkthrough of [06_snake_game/src/main.cpp](../06_snake_game/src/main.cpp) (294 lines)
1. **Value types (`lines 15-21`):** `Vec2` (with `operator==`) and strongly typed `enum class Direction`.
2. **RAII `ConsoleGuard` (`lines 26-52`):**
   - Constructor saves `CONSOLE_CURSOR_INFO`, hides the blinking cursor, and clears screen once.
   - Destructor **always restores** the user's original cursor visibility and colors even on early exit.
   - `move_home()` calls `SetConsoleCursorPosition(out_, {0, 0})` to overwrite the previous frame in-place (zero screen flicker!).
3. **`Snake` entity (`lines 57-105`):**
   - Stores body segments in `std::deque<Vec2>` → **O(1) `push_front(next_head)`** and **O(1) `pop_back()`** when moving!
   - Blocks illegal 180° reversals so pressing opposite arrow never kills you instantly.
4. **`GameEngine` (`lines 107-235`):**
   - `tick()` checks wall collision, self collision, and food eating (grows snake, increments score, speeds up `tick_sec_` down to `0.055s`, saves best score to `snake_highscore.txt`).
   - `render_frame()` builds the entire frame into a single `std::ostringstream` and writes it once per frame.
5. **Fixed-timestep accumulator game loop (`lines 253-279`):**
   - Polls non-blocking keyboard input (`_kbhit()` / `_getch()`, handling two-byte extended arrow key codes `0` / `224`) at ~60 Hz.
   - Accumulates real elapsed time `dt` and runs deterministic `tick()` steps whenever `accumulator >= tick_interval_sec()` — the exact core loop pattern used in professional 2D/3D game engines!
   - Supports `--self-test` for headless automated verification.
