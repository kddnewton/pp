cmake_minimum_required(VERSION 3.10)
project(prettier_printer C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

add_compile_options(-Wall -Wextra -Wpedantic -Werror)
option(PP_SANITIZERS "Enable ASAN + UBSAN" ON)

if(PP_SANITIZERS)
    set(SAN_FLAGS "-fsanitize=address,undefined -fno-omit-frame-pointer")
    set(CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG} ${SAN_FLAGS}")
    set(CMAKE_EXE_LINKER_FLAGS_DEBUG "${CMAKE_EXE_LINKER_FLAGS_DEBUG} ${SAN_FLAGS}")
    set(CMAKE_SHARED_LINKER_FLAGS_DEBUG "${CMAKE_SHARED_LINKER_FLAGS_DEBUG} ${SAN_FLAGS}")
endif()

add_library(pp STATIC
    src/pp_arena.c
    src/pp_doc.c
    src/pp_render.c
)

target_include_directories(pp
    PUBLIC  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)

enable_testing()

add_executable(test_pp tests/test_pp.c)
target_link_libraries(test_pp PRIVATE pp)
add_test(NAME test_pp COMMAND test_pp)
