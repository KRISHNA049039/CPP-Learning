# Profiling, Low-Level Inspection & Memory Dumps (GCC / Windows)

You already have a complete low-level inspection toolkit in `C:\msys64\ucrt64\bin`. Here is how to use every tool like a systems engineer.

---

## 1. Binary & Symbol Inspection (`size`, `nm`, `objdump`, `addr2line`)

```powershell
# Section sizes (.text code, .data initialized globals, .bss zeroed globals)
size .\bin\00_fundamentals.exe

# List all symbols (demangled with -C)
nm -C .\bin\00_fundamentals.exe | Select-String "Shape"

# Disassemble a specific function in readable Intel syntax!
objdump -d -C -M intel .\bin\02_cpu_profiling.exe | Select-String -Context 0,25 "<branch_demo"

# Map a crash address (e.g. 0x140001a3c) back to source file & line number
addr2line -e .\bin\01_memory_internals.exe -f -C 0x140001a3c
```

---

## 2. Debugging with GDB (`gdb`)

Compile with `-g -O0` (or `-g -O1` for realistic layout). Then:
```powershell
gdb .\bin\01_memory_internals.exe
```

Essential GDB commands:
```text
break main             # Set breakpoint at main()
break file.cpp:42      # Break at line 42
run                    # Start program (or: run --crash-dump)
next (n)               # Step over line
step (s)               # Step into function
continue (c)           # Run until next breakpoint/crash
backtrace (bt)         # Full call stack (bt full shows local vars!)
info locals            # Print local variables
info registers         # Dump CPU registers (rax, rbx, rsp, rip...)
p my_var               # Print expression
x/16xb &my_var         # Raw hex memory dump: 16 bytes starting at &my_var
x/4gx &my_var          # 4 64-bit hex words starting at &my_var
disassemble /m main    # Disassembly interleaved with C++ source lines!
watch my_var           # Hardware watchpoint: break whenever memory changes!
quit
```

---

## 3. CPU Profiling with `gprof`

1. Compile with `-pg -g -O2`:
   ```powershell
   mingw32-make profile_cpu
   ```
2. Run it (writes `gmon.out` in the current directory on normal exit):
   ```powershell
   .\bin\02_cpu_profiling_prof.exe
   ```
3. Generate the flat profile + call graph:
   ```powershell
   gprof .\bin\02_cpu_profiling_prof.exe gmon.out > cpu_report.txt
   Get-Content cpu_report.txt | Select-Object -First 60
   ```
   - **Flat profile:** `% time`, `self seconds`, `calls` — immediately reveals hot functions!
   - **Call graph:** shows *who* called each hot function and how much time rolled up.

> **Modern Windows alternative:** **Tracy Profiler** (frame-accurate C++ instrumentation), **Intel VTune** (hardware perf counters: L1/L2/L3 cache misses, branch mispredicts, IPC), or **Visual Studio Performance Profiler** (sampling profiler, free Community edition).

---

## 4. Monitoring Memory Leaks & Heap Allocations

Since MSYS2 UCRT64 GCC does not bundle `libasan`, you have **three rock-solid techniques**:

1. **Custom Global `operator new` / `delete` Tracker** (built into `01_memory_internals`):
   Intercepts every C++ heap allocation, records `{address, size, id}`, reports live bytes, peak bytes, allocation count, and prints exact **leaked allocations** at program exit!
2. **Process Memory Monitoring via OS API** (built into `02_cpu_profiling` & `03_web_sse_server`):
   Calls Windows `GetProcessMemoryInfo` (`psapi.lib`) to track:
   - `WorkingSetSize` (physical RAM currently paged in)
   - `PeakWorkingSetSize`
   - `PagefileUsage` (private committed virtual memory — steady climb = leak!)
3. **Hex Memory Dumper** (built into `01_memory_internals`):
   Prints raw bytes + ASCII side-by-side to observe **endianness** (x86-64 is little-endian: `0x12345678` is stored as `78 56 34 12`), IEEE-754 float bits, struct padding garbage, and **vtable pointers**.

*(Tip: You also have **WSL** installed — inside Ubuntu WSL you can use `g++ -fsanitize=address,undefined` and `valgrind --leak-check=full` plus Linux `perf stat` for hardware cache/branch counters!)*

---

## 5. Windows Crash Minidumps (`.dmp`)

Real production servers don't crash while attached to a debugger — they write a **minidump (`.dmp`)** file capturing thread stacks, CPU registers, loaded modules, and memory around the crash.

`01_memory_internals` installs a `SetUnhandledExceptionFilter` handler that calls Windows `MiniDumpWriteDump` (from `dbghelp.dll`). Test it yourself:
```powershell
.\bin\01_memory_internals.exe --crash-dump
```
It intentionally triggers a controlled null-pointer dereference and writes `crash_dump.dmp` to the working directory!

### How to inspect `crash_dump.dmp`:
- **WinDbg** (free from Microsoft Store): File → Open Dump File → run `!analyze -v` and `k` (call stack).
- **Visual Studio**: Open `crash_dump.dmp` directly.
- **Note on symbols:** GCC writes DWARF debug info while WinDbg prefers PDB symbols, so for full line-number mapping from a crash address in a GCC binary, take the faulting `RIP` address from the dump and run:
  ```powershell
  addr2line -e .\bin\01_memory_internals.exe -f -C <FAULT_ADDRESS>
  ```
