# SPDX-License-Identifier: Apache-2.0
# FEPLib power phases on FreeRTOS for the NUCLEO-L476RG: the same cycles and phases as the
# Zephyr example feplib_power_phases.
#
#   cmake -G Ninja -S Source/Examples/FreeRTOS/feplib_power_phases_nucleo_l476rg -B build/freertos_power
#   cmake --build build/freertos_power
#
# Shares the toolchain file, linker script, FreeRTOSConfig.h and stm32l4xx_hal_conf.h with
# ../feplib_freertos_nucleo_l476rg. The FreeRTOS kernel, CMSIS and the STM32L4 HAL are
# downloaded at configure time (same pinned versions); pass -DFETCHCONTENT_BASE_DIR=<dir> to
# share one download between build folders. See README.md in this folder.

cmake_minimum_required(VERSION 3.20)

set(BASE_EXAMPLE ${CMAKE_CURRENT_SOURCE_DIR}/../feplib_freertos_nucleo_l476rg)

if(NOT CMAKE_TOOLCHAIN_FILE)
  set(CMAKE_TOOLCHAIN_FILE ${BASE_EXAMPLE}/cmake/arm-none-eabi.cmake)
endif()

project(feplib_power_phases_nucleo_l476rg C ASM)

set(APP_CYCLES      10  CACHE STRING "Cycles between Program Start and Program End")
set(APP_PHASE_MS    500 CACHE STRING "Length of each phase (ms)")
set(APP_FLASH_PAGES 2   CACHE STRING "Flash pages erased and programmed per cycle (1 to 16)")

# ----------------------------------------------------------------------------------------------
# Dependencies (sources only: SOURCE_SUBDIR keeps their own CMake files out of the build)
# ----------------------------------------------------------------------------------------------
include(FetchContent)

FetchContent_Declare(freertos_kernel
  GIT_REPOSITORY https://github.com/FreeRTOS/FreeRTOS-Kernel.git
  GIT_TAG        V11.1.0
  GIT_SHALLOW    TRUE
  SOURCE_SUBDIR  none)
FetchContent_Declare(cmsis_core
  GIT_REPOSITORY https://github.com/STMicroelectronics/cmsis-core.git
  GIT_TAG        v5.9.0
  GIT_SHALLOW    TRUE
  SOURCE_SUBDIR  none)
FetchContent_Declare(cmsis_device_l4
  GIT_REPOSITORY https://github.com/STMicroelectronics/cmsis-device-l4.git
  GIT_TAG        v1.7.5
  GIT_SHALLOW    TRUE
  SOURCE_SUBDIR  none)
FetchContent_Declare(stm32l4xx_hal_driver
  GIT_REPOSITORY https://github.com/STMicroelectronics/stm32l4xx-hal-driver.git
  GIT_TAG        v1.13.6
  GIT_SHALLOW    TRUE
  SOURCE_SUBDIR  none)
FetchContent_MakeAvailable(freertos_kernel cmsis_core cmsis_device_l4 stm32l4xx_hal_driver)

# ----------------------------------------------------------------------------------------------
# STM32L4 device support and HAL
# ----------------------------------------------------------------------------------------------
set(DEV ${cmsis_device_l4_SOURCE_DIR})
set(HAL ${stm32l4xx_hal_driver_SOURCE_DIR}/Src)

add_library(stm32l4 STATIC
  ${DEV}/Source/Templates/gcc/startup_stm32l476xx.s
  ${DEV}/Source/Templates/system_stm32l4xx.c
  ${HAL}/stm32l4xx_hal.c
  ${HAL}/stm32l4xx_hal_cortex.c
  ${HAL}/stm32l4xx_hal_dma.c
  ${HAL}/stm32l4xx_hal_flash.c
  ${HAL}/stm32l4xx_hal_flash_ex.c
  ${HAL}/stm32l4xx_hal_gpio.c
  ${HAL}/stm32l4xx_hal_pwr.c
  ${HAL}/stm32l4xx_hal_pwr_ex.c
  ${HAL}/stm32l4xx_hal_rcc.c
  ${HAL}/stm32l4xx_hal_rcc_ex.c
  ${HAL}/stm32l4xx_hal_uart.c
  ${HAL}/stm32l4xx_hal_uart_ex.c)
target_include_directories(stm32l4 PUBLIC
  ${BASE_EXAMPLE}/inc
  ${stm32l4xx_hal_driver_SOURCE_DIR}/Inc
  ${DEV}/Include
  ${cmsis_core_SOURCE_DIR}/Include)
target_compile_definitions(stm32l4 PUBLIC STM32L476xx USE_HAL_DRIVER)

# ----------------------------------------------------------------------------------------------
# FreeRTOS kernel (static allocation only, no heap)
# ----------------------------------------------------------------------------------------------
set(RTOS ${freertos_kernel_SOURCE_DIR})

add_library(freertos STATIC
  ${RTOS}/tasks.c
  ${RTOS}/queue.c
  ${RTOS}/list.c
  ${RTOS}/portable/GCC/ARM_CM4F/port.c)
target_include_directories(freertos PUBLIC
  ${BASE_EXAMPLE}/inc
  ${RTOS}/include
  ${RTOS}/portable/GCC/ARM_CM4F)
target_link_libraries(freertos PUBLIC stm32l4)

# ----------------------------------------------------------------------------------------------
# FEPLib: core library plus the STM32 HAL port and FreeRTOS OS layer
# ----------------------------------------------------------------------------------------------
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../../FEPLib feplib)
target_compile_definitions(feplib PUBLIC FEPLIB_CFG_HANDSHAKE_ATTEMPTS=10)

# ----------------------------------------------------------------------------------------------
# Application
# ----------------------------------------------------------------------------------------------
add_executable(feplib_power_phases src/main.c src/power_board.c)
set_target_properties(feplib_power_phases PROPERTIES SUFFIX .elf C_STANDARD 11)
target_include_directories(feplib_power_phases PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/inc)
target_compile_options(feplib_power_phases PRIVATE -Wall -Wextra)
target_compile_definitions(feplib_power_phases PRIVATE
  FEPLIB_STM32_HAL_HEADER="stm32l4xx_hal.h"
  APP_CYCLES=${APP_CYCLES}
  APP_PHASE_MS=${APP_PHASE_MS}u
  APP_FLASH_PAGES=${APP_FLASH_PAGES}u)
target_link_libraries(feplib_power_phases PRIVATE
  feplib feplib::port_stm32_hal feplib::os_freertos freertos stm32l4)
target_link_options(feplib_power_phases PRIVATE
  -T${BASE_EXAMPLE}/STM32L476RGTX_FLASH.ld
  -Wl,-Map=$<TARGET_FILE_DIR:feplib_power_phases>/feplib_power_phases.map)

find_program(ARM_OBJCOPY arm-none-eabi-objcopy REQUIRED)
find_program(ARM_SIZE    arm-none-eabi-size    REQUIRED)
add_custom_command(TARGET feplib_power_phases POST_BUILD
  COMMAND ${ARM_OBJCOPY} -O binary $<TARGET_FILE:feplib_power_phases>
          $<TARGET_FILE_DIR:feplib_power_phases>/feplib_power_phases.bin
  COMMAND ${ARM_SIZE} $<TARGET_FILE:feplib_power_phases>
  VERBATIM)
