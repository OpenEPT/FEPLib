# SPDX-License-Identifier: Apache-2.0
# FEPLib FreeRTOS example for the NUCLEO-L476RG (STM32 HAL port + FreeRTOS OS layer)
#
#   cmake -G Ninja -S Source/Examples/FreeRTOS/feplib_freertos_nucleo_l476rg -B build/freertos
#   cmake --build build/freertos
#
# No probe? Add -DFEPLIB_EMULATOR=ON and run Scripts/probe_emulator.py on the ST-LINK COM port.
# The FreeRTOS kernel, CMSIS and the STM32L4 HAL are downloaded at configure time. Pass
# -DFETCHCONTENT_BASE_DIR=<dir> to keep them in one place for several build folders.
# See README.md in this folder.

cmake_minimum_required(VERSION 3.20)

if(NOT CMAKE_TOOLCHAIN_FILE)
  set(CMAKE_TOOLCHAIN_FILE ${CMAKE_CURRENT_SOURCE_DIR}/cmake/arm-none-eabi.cmake)
endif()

project(feplib_freertos_nucleo_l476rg C ASM)

option(FEPLIB_EMULATOR "FEPLib on the ST-LINK virtual COM port, for Scripts/probe_emulator.py" OFF)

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
  ${CMAKE_CURRENT_SOURCE_DIR}/inc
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
  ${CMAKE_CURRENT_SOURCE_DIR}/inc
  ${RTOS}/include
  ${RTOS}/portable/GCC/ARM_CM4F)
target_link_libraries(freertos PUBLIC stm32l4)

# ----------------------------------------------------------------------------------------------
# FEPLib: core library plus the STM32 HAL port and FreeRTOS OS layer
# ----------------------------------------------------------------------------------------------
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../../FEPLib feplib)

if(FEPLIB_EMULATOR)
  # Keep sending START until the emulator answers, so the script can be started any time.
  target_compile_definitions(feplib PUBLIC FEPLIB_CFG_HANDSHAKE_ATTEMPTS=0)
else()
  target_compile_definitions(feplib PUBLIC FEPLIB_CFG_HANDSHAKE_ATTEMPTS=10)
endif()

# ----------------------------------------------------------------------------------------------
# Application
# ----------------------------------------------------------------------------------------------
add_executable(feplib_freertos src/main.c src/board.c)
set_target_properties(feplib_freertos PROPERTIES SUFFIX .elf C_STANDARD 11)
target_compile_options(feplib_freertos PRIVATE -Wall -Wextra)
target_compile_definitions(feplib_freertos PRIVATE
  FEPLIB_STM32_HAL_HEADER="stm32l4xx_hal.h"
  $<$<BOOL:${FEPLIB_EMULATOR}>:FEPLIB_EXAMPLE_EMULATOR=1>)
target_link_libraries(feplib_freertos PRIVATE
  feplib feplib::port_stm32_hal feplib::os_freertos freertos stm32l4)
target_link_options(feplib_freertos PRIVATE
  -T${CMAKE_CURRENT_SOURCE_DIR}/STM32L476RGTX_FLASH.ld
  -Wl,-Map=$<TARGET_FILE_DIR:feplib_freertos>/feplib_freertos.map)

find_program(ARM_OBJCOPY arm-none-eabi-objcopy REQUIRED)
find_program(ARM_SIZE    arm-none-eabi-size    REQUIRED)
add_custom_command(TARGET feplib_freertos POST_BUILD
  COMMAND ${ARM_OBJCOPY} -O binary $<TARGET_FILE:feplib_freertos>
          $<TARGET_FILE_DIR:feplib_freertos>/feplib_freertos.bin
  COMMAND ${ARM_SIZE} $<TARGET_FILE:feplib_freertos>
  VERBATIM)
