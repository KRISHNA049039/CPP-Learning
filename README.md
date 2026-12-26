# C++ Systems Mastery Lab (GCC 15.2 / Windows MSYS2 UCRT64)

Welcome to your hands-on C++ systems engineering playground. Your system **already has** a modern GCC toolchain installed and on `PATH`:

| Tool | Version / Path | Purpose |
|------|----------------|---------|
| `gcc` / `g++` | 15.2.0 (`C:\msys64\ucrt64\bin`) | C & C++20/23 compiler |
| `gdb` | 16.3 | Interactive debugger, stack traces, memory inspection |
| `mingw32-make` | MSYS2 UCRT64 | Build automation |
| `objdump` | GNU binutils | Disassembly (`-d -C -M intel`) and section inspection |
| `nm` / `c++filt` | GNU binutils | Symbol tables & C++ name demangling |
| `size` | GNU binutils | `.text` / `.data` / `.bss` binary section sizes |
| `gprof` | GNU binutils | Call-graph CPU profiling (with `-pg`) |
| `addr2line` | GNU binutils | Map raw crash addresses back to file + line |
| `ar` / `strip` | GNU binutils | Create static libraries (`.a`), strip debug symbols |

> **Note about AddressSanitizer (ASan) on Windows MinGW:** MSYS2 UCRT64 GCC does not ship `libasan.a`. Instead, this lab includes a custom **C++ allocation tracker & leak detector** (overloading global `operator new` / `delete`), **raw hex memory dumps**, and a **Windows crash minidump generator** (`MiniDumpWriteDump` via `dbghelp`). For ASan/Valgrind later, you also have WSL available.

---

## Learning Roadmap & Projects

### Guides (`docs/`)
1. [01_cpp_libraries_and_headers.md](docs/01_cpp_libraries_and_headers.md) — Header files, compilation/linking pipeline, ODR, static vs shared libraries, `extern "C"`, name mangling.
2. [02_storage_classes_and_memory_model.md](docs/02_storage_classes_and_memory_model.md) — `auto`, `static`, `extern`, `thread_local`, `mutable`, memory segments, stack vs heap, alignment & padding.
3. [03_oop_and_modern_cpp.md](docs/03_oop_and_modern_cpp.md) — OOP pillars, RAII, Rule of 0/3/5, move semantics, vtables/vptrs, templates.
4. [04_profiling_and_memory_dumps.md](docs/04_profiling_and_memory_dumps.md) — GDB, `objdump`, `nm`, `size`, `gprof`, `addr2line`, heap tracking, and Windows `.dmp` minidumps.

### Runnable Projects
| # | Folder | What You Learn & Build | Run Command |
|---|--------|------------------------|-------------|
| 00 | `00_fundamentals/` | Multi-file headers, static lib (`libshapes.a`), storage classes, OOP, vtable size, Rule of 5 live trace | `.\bin\00_fundamentals.exe` |
| 01 | `01_memory_internals/` | Segment addresses (`.text`/`.rodata`/`.data`/`.bss`/stack/heap/TLS), padding, custom `new`/`delete` leak detector, Arena allocator benchmark, hex dumper, Windows crash `.dmp` generator | `.\bin\01_memory_internals.exe` (`--crash-dump` to generate a minidump) |
| 02 | `02_cpu_profiling/` | RDTSC/chrono micro-benchmarking, cache locality (row vs col major), branch prediction (sorted vs unsorted), false sharing (`alignas(64)`), live Windows CPU & RAM monitor | `.\bin\02_cpu_profiling.exe` |
| 03 | `03_networking_http_sse/` | RAII Winsock2 TCP server, HTTP/1.1 router, live **Server-Sent Events (SSE)** stream at `/events`, JSON metrics at `/api/metrics`, built-in live browser dashboard at `/` | `.\bin\03_web_sse_server.exe 8080` |
| 04 | `04_mini_pandas/` | Columnar DataFrame library compiled as a real static library (`libminipandas.a`), null validity bitmaps, `read_csv`, `describe`, `filter`, `select`, `sort_by`, `group_by` aggregations, computed columns | `.\bin\04_mini_pandas.exe` |
| 05 | `05_mini_spark/` | Spark-like **lazy DAG / RDD** distributed engine with Map, Shuffle (hash partitioning), and Reduce stages running over **real TCP sockets** (Driver + Worker processes or single-command local mode) | `.\bin\05_mini_spark.exe --mode=local` |
| 06 | `06_snake_game/` | Flicker-free Win32 Console Snake game with fixed-timestep loop, RAII console guard, OOP entities, and persistent high score | `.\bin\06_snake_game.exe` |

---

## Quick Build Commands

Build everything at once using `mingw32-make`:
```powershell
mingw32-make all
```

Or build a single module:
```powershell
mingw32-make 00_fundamentals
mingw32-make 01_memory_internals
mingw32-make 02_cpu_profiling
mingw32-make 03_networking_http_sse
mingw32-make 04_mini_pandas
mingw32-make 05_mini_spark
mingw32-make 06_snake_game
```

Build with profiling flags (`-pg`) for `gprof` on the CPU lab:
```powershell
mingw32-make profile_cpu
.\bin\02_cpu_profiling_prof.exe
gprof .\bin\02_cpu_profiling_prof.exe gmon.out > cpu_report.txt
```

Clean build artifacts:
```powershell
mingw32-make clean
```

## Optional: Installing Extra Packages with MSYS2
Your MSYS2 installation has `pacman` at `C:\msys64\usr\bin\pacman.exe`. If you ever want CMake, Ninja, or Raylib (for 2D/3D GUI games):
```powershell
C:\msys64\usr\bin\pacman.exe -S mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja
C:\msys64\usr\bin\pacman.exe -S mingw-w64-ucrt-x86_64-raylib
```
