cmake_minimum_required(VERSION 4.0)

project ( KernelMPC5674F C CXX ASM )

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(LIBRARIES_DIR	    ${CMAKE_SOURCE_DIR}/libs)

include(FetchContent)
include(cmake/Runtime.cmake)

FetchContent_Declare(
    EmbeddedIOServices
    GIT_REPOSITORY https://github.com/FL0WL0W/EmbeddedIOServices
    GIT_TAG        main
    GIT_PROGRESS   TRUE
    GIT_SHALLOW    TRUE
    SOURCE_DIR  ${LIBRARIES_DIR}/EmbeddedIOServices
)

FetchContent_MakeAvailable(EmbeddedIOServices)

target_link_libraries(EmbeddedIOServices PUBLIC e200_runtime)
set(EmbeddedIOServicesHardwareAbstraction_Path "${embeddedioservices_SOURCE_DIR}/HardwareAbstractions/MPC5xxx")

include_directories(include)
include_directories(${EmbeddedIOServicesHardwareAbstraction_Path}/include)

file(GLOB_RECURSE USER_CSOURCES src/*.c)
file(GLOB_RECURSE USER_CSOURCES_Templates src/*_template.c)
IF(USER_CSOURCES_Templates)
        list(REMOVE_ITEM USER_CSOURCES ${USER_CSOURCES_Templates})
ENDIF()
file(GLOB_RECURSE USER_CXXSOURCES CONFIGURE_DEPENDS src/*.cpp)
file(GLOB_RECURSE USER_CXXSOURCES_Templates src/*_template.cpp)
IF(USER_CXXSOURCES_Templates)
        list(REMOVE_ITEM USER_CXXSOURCES ${USER_CXXSOURCES_Templates})
ENDIF()
set(EmbeddedIOServiceHardwareAbstraction_SRCS
    ${EmbeddedIOServicesHardwareAbstraction_Path}/src/MPC5xxxSystemClockService.cpp
    ${EmbeddedIOServicesHardwareAbstraction_Path}/src/MPC56xxSystemClockService.cpp
    ${EmbeddedIOServicesHardwareAbstraction_Path}/src/MPC5xxxFlexCAN2Service.cpp
)

list(FILTER USER_CXXSOURCES EXCLUDE REGEX "/(WatchdogE92|WatchdogGPEC2A|ON20845-007Device)[.]cpp$")

set(KERNEL_VARIANTS "E92;GPEC2A" CACHE STRING "Kernel variants to build: E92, GPEC2A, or both")
set(selected_variants ${KERNEL_VARIANTS})
if(NOT selected_variants)
    message(FATAL_ERROR "KERNEL_VARIANTS must select E92, GPEC2A, or both")
endif()
list(REMOVE_DUPLICATES selected_variants)

foreach(variant IN LISTS selected_variants)
    if(variant STREQUAL "E92")
        set(kernel_target firmware.elf)
        set(kernel_dir "${CMAKE_CURRENT_BINARY_DIR}")
        set(watchdog_sources
            src/WatchdogE92.cpp
            src/ON20845-007Device.cpp
            ${EmbeddedIOServicesHardwareAbstraction_Path}/src/MPC5xxxSPIService.cpp)
    elseif(variant STREQUAL "GPEC2A")
        set(kernel_target firmware-gpec2a.elf)
        set(kernel_dir "${CMAKE_CURRENT_BINARY_DIR}/GPEC2A")
        set(watchdog_sources src/WatchdogGPEC2A.cpp)
    else()
        message(FATAL_ERROR "Unknown kernel variant: ${variant}")
    endif()

    file(MAKE_DIRECTORY "${kernel_dir}")
    add_executable(${kernel_target}
        ${USER_CSOURCES} ${USER_CXXSOURCES} ${EmbeddedIOServiceHardwareAbstraction_SRCS}
        ${watchdog_sources} startup_mpc5674f.S)
    set_target_properties(${kernel_target} PROPERTIES
        LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/MPC5674_RAM.ld"
        RUNTIME_OUTPUT_DIRECTORY "${kernel_dir}"
        OUTPUT_NAME firmware.elf)
    target_compile_definitions(${kernel_target} PRIVATE MPC5674F ECU_${variant})
    target_link_libraries(${kernel_target} EmbeddedIOServices)
    target_link_options(${kernel_target} PRIVATE "-Wl,-Map,${kernel_dir}/firmware.map")

    set(hex_file "${kernel_dir}/Kernel-${variant}.hex")
    set(bin_file "${kernel_dir}/Kernel-${variant}.bin")
    add_custom_command(TARGET ${kernel_target} POST_BUILD
        COMMAND "${CMAKE_OBJCOPY}" -O ihex $<TARGET_FILE:${kernel_target}> "${hex_file}"
        COMMAND "${CMAKE_OBJCOPY}" -O binary $<TARGET_FILE:${kernel_target}> "${bin_file}"
        COMMAND "${CMAKE_SIZE}" $<TARGET_FILE:${kernel_target}>
        BYPRODUCTS "${hex_file}" "${bin_file}"
        VERBATIM)
endforeach()
