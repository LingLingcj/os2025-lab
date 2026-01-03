cmake_minimum_required(VERSION 3.12)

set(CMAKE_SYSTEM_NAME "Generic") # 目标系统(baremental)：  cmake/tool_chain/uniproton_tool_chain_gcc_arm64.cmake 写的是Linux
set(CMAKE_SYSTEM_PROCESSOR "aarch64") # 目标系统CPU

# Toolchain discovery:
# - Preferred: aarch64-none-elf-* tools available in PATH (e.g. inside the Docker image).
# - Optional: set TOOLCHAIN_PATH (or env TOOLCHAIN_PATH) to a directory containing bin/aarch64-none-elf-gcc.
set(TOOLCHAIN_PATH "" CACHE PATH "Root directory of the aarch64-none-elf toolchain")
if(NOT TOOLCHAIN_PATH AND DEFINED ENV{TOOLCHAIN_PATH})
    set(TOOLCHAIN_PATH "$ENV{TOOLCHAIN_PATH}")
endif()
if(TOOLCHAIN_PATH)
    list(APPEND CMAKE_PROGRAM_PATH "${TOOLCHAIN_PATH}/bin")
endif()

find_program(AARCH64_NONE_ELF_GCC aarch64-none-elf-gcc)
find_program(AARCH64_NONE_ELF_GXX aarch64-none-elf-g++)
find_program(AARCH64_NONE_ELF_LD aarch64-none-elf-ld)
find_program(AARCH64_NONE_ELF_OBJCOPY aarch64-none-elf-objcopy)
if(NOT AARCH64_NONE_ELF_GCC OR NOT AARCH64_NONE_ELF_GXX OR NOT AARCH64_NONE_ELF_LD OR NOT AARCH64_NONE_ELF_OBJCOPY)
    message(FATAL_ERROR "aarch64-none-elf toolchain not found. Set TOOLCHAIN_PATH (or env TOOLCHAIN_PATH) or use the Docker environment in README.md.")
endif()

set(CMAKE_C_COMPILER ${AARCH64_NONE_ELF_GCC})
set(CMAKE_CXX_COMPILER ${AARCH64_NONE_ELF_GXX})
set(CMAKE_ASM_COMPILER ${AARCH64_NONE_ELF_GCC})
set(CMAKE_LINKER ${AARCH64_NONE_ELF_LD})
set(CMAKE_OBJCOPY ${AARCH64_NONE_ELF_OBJCOPY})

# 定义编译和链接等选项
set(CC_OPTION "-Os   -Wformat-signedness    -Wl,--build-id=none   -fno-PIE -fno-PIE --specs=nosys.specs -fno-builtin -fno-dwarf2-cfi-asm -fomit-frame-pointer -fzero-initialized-in-bss -fdollars-in-identifiers -ffunction-sections -fdata-sections -fno-aggressive-loop-optimizations -fno-optimize-strlen -fno-schedule-insns -fno-inline-small-functions -fno-inline-functions-called-once -fno-strict-aliasing -finline-limit=20  -mlittle-endian -nostartfiles -funwind-tables")
set(AS_OPTION "-Os   -Wformat-signedness    -Wl,--build-id=none   -fno-PIE -fno-PIE --specs=nosys.specs -fno-builtin -fno-dwarf2-cfi-asm -fomit-frame-pointer -fzero-initialized-in-bss -fdollars-in-identifiers -ffunction-sections -fdata-sections -fno-aggressive-loop-optimizations -fno-optimize-strlen -fno-schedule-insns -fno-inline-small-functions -fno-inline-functions-called-once -fno-strict-aliasing -finline-limit=20  -mlittle-endian -nostartfiles -funwind-tables")
set(LD_OPTION " ")
set(CMAKE_C_FLAGS "${CC_OPTION} ")
set(CMAKE_ASM_FLAGS "${AS_OPTION} ")
set(CMAKE_LINK_FLAGS "${LD_OPTION} -T ${CMAKE_CURRENT_SOURCE_DIR}/aarch64-kp.ld") # 指定链接脚本
set(CMAKE_EXE_LINKER_FLAGS "${LD_OPTION} -T ${CMAKE_CURRENT_SOURCE_DIR}/aarch64-kp.ld") # 指定链接脚本
set (CMAKE_C_LINK_FLAGS " ")
set (CMAKE_CXX_LINK_FLAGS " ")

set(HOME_PATH ${CMAKE_CURRENT_SOURCE_DIR})

set(APP "miniEuler.elf") # APP变量，后面会用到 ${APP}
set(ELF_FILE ${CMAKE_CURRENT_SOURCE_DIR}/../build/miniEuler.elf)
set(MAP_FILE ${CMAKE_CURRENT_SOURCE_DIR}/../build/miniEuler.map)
set(BIN_FILE ${CMAKE_CURRENT_SOURCE_DIR}/../build/miniEuler.bin)
project(${APP} LANGUAGES C ASM) # 工程名及所用语言
set(CMAKE_BUILD_TYPE Debug) # 生成 Debug 版本

include_directories( # include 目录
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/bsp
)

add_subdirectory(bsp) # 包含子文件夹的内容
add_subdirectory(kernel)

list(APPEND OBJS $<TARGET_OBJECTS:shell> $<TARGET_OBJECTS:sem> $<TARGET_OBJECTS:hwi> $<TARGET_OBJECTS:bsp> $<TARGET_OBJECTS:tick> $<TARGET_OBJECTS:task> $<TARGET_OBJECTS:sched> $<TARGET_OBJECTS:sys>)
add_executable(${APP} main.c ${OBJS}) # 可执行文件

add_custom_command(
    TARGET ${APP}
    POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary ${ELF_FILE} ${BIN_FILE}
)
