# Makefile for C++ Systems Mastery Lab (MSYS2 UCRT64 / mingw32-make)
CXX      := g++
AR       := ar
CXXFLAGS := -std=c++20 -Wall -Wextra -Wpedantic -O2
DBGFLAGS := -std=c++20 -Wall -Wextra -Wpedantic -g -O0
BIN      := bin
BUILD    := build

.PHONY: all clean dirs \
        00_fundamentals 01_memory_internals 02_cpu_profiling profile_cpu \
        03_networking_http_sse 04_mini_pandas 05_mini_spark 06_snake_game

all: dirs \
     00_fundamentals \
     01_memory_internals \
     02_cpu_profiling \
     03_networking_http_sse \
     04_mini_pandas \
     05_mini_spark \
     06_snake_game

dirs:
	@if not exist "$(BIN)" mkdir "$(BIN)"
	@if not exist "$(BUILD)" mkdir "$(BUILD)"

# 00: Fundamentals (demonstrates headers, separate compilation, static lib libshapes.a)
00_fundamentals: dirs
	$(CXX) $(CXXFLAGS) -I00_fundamentals/include -c 00_fundamentals/src/shapes.cpp -o $(BUILD)/shapes.o
	$(CXX) $(CXXFLAGS) -I00_fundamentals/include -c 00_fundamentals/src/storage_demo.cpp -o $(BUILD)/storage_demo.o
	$(AR) rcs $(BUILD)/libshapes.a $(BUILD)/shapes.o
	$(CXX) $(CXXFLAGS) -I00_fundamentals/include 00_fundamentals/src/main.cpp $(BUILD)/storage_demo.o -L$(BUILD) -lshapes -o $(BIN)/00_fundamentals.exe

# 01: Memory internals (debug symbols kept so GDB/addr2line/minidump work nicely)
01_memory_internals: dirs
	$(CXX) -std=c++20 -Wall -Wextra -g -O1 01_memory_internals/src/main.cpp -ldbghelp -o $(BIN)/01_memory_internals.exe

# 02: CPU utilization & low-level profiling
02_cpu_profiling: dirs
	$(CXX) $(CXXFLAGS) 02_cpu_profiling/src/main.cpp -lpsapi -pthread -o $(BIN)/02_cpu_profiling.exe

# 02 (gprof instrumented build)
profile_cpu: dirs
	$(CXX) -std=c++20 -Wall -O2 -pg -g 02_cpu_profiling/src/main.cpp -lpsapi -pthread -o $(BIN)/02_cpu_profiling_prof.exe

# 03: Networking HTTP/1.1 + SSE server
03_networking_http_sse: dirs
	$(CXX) $(CXXFLAGS) 03_networking_http_sse/src/main.cpp -lws2_32 -lpsapi -pthread -o $(BIN)/03_web_sse_server.exe

# 04: Mini-Pandas columnar DataFrame library (built as static library libminipandas.a)
04_mini_pandas: dirs
	$(CXX) $(CXXFLAGS) -I04_mini_pandas/include -c 04_mini_pandas/src/dataframe.cpp -o $(BUILD)/dataframe.o
	$(AR) rcs $(BUILD)/libminipandas.a $(BUILD)/dataframe.o
	$(CXX) $(CXXFLAGS) -I04_mini_pandas/include 04_mini_pandas/src/main.cpp -L$(BUILD) -lminipandas -o $(BIN)/04_mini_pandas.exe

# 05: Mini-Spark distributed RDD engine (TCP Driver + Workers)
05_mini_spark: dirs
	$(CXX) $(CXXFLAGS) -I05_mini_spark/include 05_mini_spark/src/main.cpp -lws2_32 -pthread -o $(BIN)/05_mini_spark.exe

# 06: Terminal Snake game (Win32 Console API)
06_snake_game: dirs
	$(CXX) $(CXXFLAGS) -I06_snake_game/include 06_snake_game/src/main.cpp -o $(BIN)/06_snake_game.exe

clean:
	@if exist "$(BIN)" rmdir /s /q "$(BIN)"
	@if exist "$(BUILD)" rmdir /s /q "$(BUILD)"
	@if exist "gmon.out" del /q "gmon.out"
	@if exist "crash_dump.dmp" del /q "crash_dump.dmp"
