cmake_minimum_required(VERSION 4.1)
project(clox C)

set(CMAKE_C_STANDARD 23)

add_executable(clox main.c lib/chunk.c lib/memory.c
    lib/debug.c
    lib/value.c
    lib/vm.c
    lib/compiler.c
    lib/scanner.c
    lib/object.c
    lib/table.c)
target_include_directories(clox PUBLIC include)
target_compile_options(clox PUBLIC "-fno-omit-frame-pointer")