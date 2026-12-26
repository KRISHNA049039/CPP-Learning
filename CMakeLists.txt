cmake_minimum_required(VERSION 3.20)

project(cpp_systems_mastery
    VERSION 1.0.0
    DESCRIPTION "Hands-on C++20 systems engineering labs (memory, CPU, HTTP/SSE, DataFrame, distributed RDD, game)"
    LANGUAGES CXX
)

# ----------------------------------------------------------------------------
# Global C++ standard & compiler settings
# ----------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Place all built executables in <build>/bin and static archives in <build>/lib
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

# Helper option to enable gprof (-pg) on CPU profiling target
option(ENABLE_GPROF "Build 02_cpu_profiling with -pg for gprof" OFF)

# Common warnings (MSVC vs GCC/Clang)
if(MSVC)
    add_compile_options(/W4)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# Find threading library (links -pthread / winpthread automatically)
find_package(Threads REQUIRED)

# ----------------------------------------------------------------------------
# 00: Fundamentals — static library + separate compilation + main executable
# ----------------------------------------------------------------------------
add_library(shapes STATIC
    00_fundamentals/src/shapes.cpp
)
target_include_directories(shapes
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/00_fundamentals/include"
)

add_executable(00_fundamentals
    00_fundamentals/src/main.cpp
    00_fundamentals/src/storage_demo.cpp
)
target_link_libraries(00_fundamentals
    PRIVATE shapes Threads::Threads
)

# ----------------------------------------------------------------------------
# 01: Memory Internals — debug info + dbghelp (Windows MiniDumpWriteDump)
# ----------------------------------------------------------------------------
add_executable(01_memory_internals
    01_memory_internals/src/main.cpp
)
if(WIN32)
    target_link_libraries(01_memory_internals PRIVATE dbghelp)
endif()
if(NOT MSVC)
    target_compile_options(01_memory_internals PRIVATE -g -O1)
endif()

# ----------------------------------------------------------------------------
# 02: CPU Profiling — Win32 psapi + threads + optional gprof (-pg)
# ----------------------------------------------------------------------------
add_executable(02_cpu_profiling
    02_cpu_profiling/src/main.cpp
)
target_link_libraries(02_cpu_profiling PRIVATE Threads::Threads)
if(WIN32)
    target_link_libraries(02_cpu_profiling PRIVATE psapi)
endif()
if(ENABLE_GPROF AND NOT MSVC)
    target_compile_options(02_cpu_profiling PRIVATE -pg -g)
    target_link_options(02_cpu_profiling PRIVATE -pg)
endif()

# ----------------------------------------------------------------------------
# 03: Networking HTTP/1.1 + SSE Web Server — Winsock2 + psapi + threads
# ----------------------------------------------------------------------------
add_executable(03_web_sse_server
    03_networking_http_sse/src/main.cpp
)
target_link_libraries(03_web_sse_server PRIVATE Threads::Threads)
if(WIN32)
    target_link_libraries(03_web_sse_server PRIVATE ws2_32 psapi)
endif()

# ----------------------------------------------------------------------------
# 04: Mini-Pandas — real static library (libminipandas.a) + demo app
# ----------------------------------------------------------------------------
add_library(minipandas STATIC
    04_mini_pandas/src/dataframe.cpp
)
target_include_directories(minipandas
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/04_mini_pandas/include"
)

add_executable(04_mini_pandas
    04_mini_pandas/src/main.cpp
)
target_link_libraries(04_mini_pandas PRIVATE minipandas)

# ----------------------------------------------------------------------------
# 05: Mini-Spark — distributed TCP RDD engine (Driver + Workers)
# ----------------------------------------------------------------------------
add_executable(05_mini_spark
    05_mini_spark/src/main.cpp
)
target_link_libraries(05_mini_spark PRIVATE Threads::Threads)
if(WIN32)
    target_link_libraries(05_mini_spark PRIVATE ws2_32)
endif()

# ----------------------------------------------------------------------------
# 06: Terminal Snake Game — Win32 Console API
# ----------------------------------------------------------------------------
add_executable(06_snake_game
    06_snake_game/src/main.cpp
)
