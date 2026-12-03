cmake_minimum_required(VERSION 3.31)
project(finkos LANGUAGES CXX ASM)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(finkos
        src/handle_trap.cpp
        src/heap.cpp
        src/ipi.cpp
        src/kernel_main.cpp
        src/mmio_driver.cpp
        src/page_alloc.cpp
        src/trap.cpp
        src/trap_entry.S
        src/vm.cpp
)

target_include_directories(finkos PRIVATE include)

target_compile_options(finkos PRIVATE
        $<$<COMPILE_LANGUAGE:CXX>:-ffreestanding>
        $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>
        $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>
)

target_link_options(finkos PRIVATE
        -nostdlib
        -T${CMAKE_CURRENT_SOURCE_DIR}/linker.ld
)
