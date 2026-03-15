cmake_minimum_required(VERSION 3.10)
project(prettier_printer C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /WX)
else()
    add_compile_options(-Wall -Wextra -Wpedantic -Werror)
endif()

option(PP_SANITIZERS "Enable ASAN + UBSAN" ON)

if(PP_SANITIZERS AND NOT MSVC)
    set(SAN_FLAGS "-fsanitize=address,undefined -fno-omit-frame-pointer")
    set(CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG} ${SAN_FLAGS}")
    set(CMAKE_EXE_LINKER_FLAGS_DEBUG "${CMAKE_EXE_LINKER_FLAGS_DEBUG} ${SAN_FLAGS}")
    set(CMAKE_SHARED_LINKER_FLAGS_DEBUG "${CMAKE_SHARED_LINKER_FLAGS_DEBUG} ${SAN_FLAGS}")
endif()

# Profiling build type (GCC/Clang only).
if(NOT MSVC)
    set(CMAKE_C_FLAGS_PROFILE "-O2 -g -pg" CACHE STRING "Flags for Profile build")
    set(CMAKE_EXE_LINKER_FLAGS_PROFILE "-pg" CACHE STRING "Linker flags for Profile build")
endif()

# Header-only library — just an include path, no source files.
add_library(pp INTERFACE)
target_include_directories(pp INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(test_pp test.c)
target_link_libraries(test_pp PRIVATE pp)

add_executable(bench_pp bench.c)
target_link_libraries(bench_pp PRIVATE pp)

# Custom targets for convenience:
#   cmake --build build --target test    (build + run tests)
#   cmake --build build --target bench   (build + run benchmarks)
#   cmake --build build --target docs    (build documentation)

add_custom_target(test
    COMMAND test_pp
    DEPENDS test_pp
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
    COMMENT "Running tests..."
)

add_custom_target(bench
    COMMAND bench_pp
    DEPENDS bench_pp
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
    COMMENT "Running benchmarks..."
)

find_program(DOXYGEN doxygen)
if(DOXYGEN)
    add_custom_target(docs
        COMMAND ${DOXYGEN} ${CMAKE_SOURCE_DIR}/Doxyfile
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        COMMENT "Building documentation..."
    )
endif()
