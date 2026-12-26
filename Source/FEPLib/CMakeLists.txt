# SPDX-License-Identifier: Apache-2.0
# OpenEPT FEPLib - CMake build
#
# Use from another CMake project (bare-metal, FreeRTOS, Linux):
#
#   add_subdirectory(path/to/Source/FEPLib feplib)
#   target_link_libraries(my_app PRIVATE feplib feplib::port_stm32_hal feplib::os_freertos)
#
# Targets:
#   feplib                 core library (static, pure C99)
#   feplib::legacy         1.x OpenEPT_ED_* compatibility API
#   feplib::port_template  starting point for a new port
#   feplib::port_stm32_hal STM32Cube HAL port   (compiled with the consumer's HAL include paths)
#   feplib::port_arduino   Arduino port          (compiled with the consumer's Arduino core)
#   feplib::os_freertos    FreeRTOS mutex layer  (compiled with the consumer's FreeRTOS include paths)
#   feplib::port_linux     Linux tty/GPIO port + pthread layer (Linux hosts only)
#
# Zephyr uses zephyr/module.yml at the repository root instead of this file.

cmake_minimum_required(VERSION 3.16)

project(feplib VERSION 2.0.0 LANGUAGES C)

option(FEPLIB_BUILD_TESTS "Build FEPLib host unit tests" OFF)
set(FEPLIB_USER_CONFIG_FILE "" CACHE STRING "Header with FEPLIB_CFG_* overrides (e.g. my_feplib_config.h)")

# ----------------------------------------------------------------------------------------------
# Core
# ----------------------------------------------------------------------------------------------
add_library(feplib STATIC src/feplib.c)
add_library(feplib::feplib ALIAS feplib)
target_include_directories(feplib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
set_target_properties(feplib PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
if(FEPLIB_USER_CONFIG_FILE)
  target_compile_definitions(feplib PUBLIC FEPLIB_USER_CONFIG_FILE="${FEPLIB_USER_CONFIG_FILE}")
endif()

# ----------------------------------------------------------------------------------------------
# Optional components (INTERFACE: sources are compiled inside the consumer's target)
# ----------------------------------------------------------------------------------------------
function(feplib_component name dir)
  add_library(feplib_${name} INTERFACE)
  add_library(feplib::${name} ALIAS feplib_${name})
  target_sources(feplib_${name} INTERFACE ${ARGN})
  target_include_directories(feplib_${name} INTERFACE ${dir})
  target_link_libraries(feplib_${name} INTERFACE feplib)
endfunction()

set(P ${CMAKE_CURRENT_SOURCE_DIR}/port)
feplib_component(legacy        ${CMAKE_CURRENT_SOURCE_DIR}/compat ${CMAKE_CURRENT_SOURCE_DIR}/compat/openept_ed.c)
feplib_component(port_template ${P}/template  ${P}/template/feplib_port_template.c)
feplib_component(port_stm32_hal ${P}/stm32_hal ${P}/stm32_hal/feplib_port_stm32_hal.c)
feplib_component(port_arduino  ${P}/arduino   ${P}/arduino/feplib_port_arduino.cpp)
feplib_component(os_freertos   ${P}/freertos  ${P}/freertos/feplib_os_freertos.c)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  add_library(feplib_port_linux STATIC ${P}/linux/feplib_port_linux.c)
  add_library(feplib::port_linux ALIAS feplib_port_linux)
  target_include_directories(feplib_port_linux PUBLIC ${P}/linux)
  find_package(Threads REQUIRED)
  target_link_libraries(feplib_port_linux PUBLIC feplib Threads::Threads)
  set_target_properties(feplib_port_linux PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON)
endif()

# ----------------------------------------------------------------------------------------------
# Tests
# ----------------------------------------------------------------------------------------------
if(FEPLIB_BUILD_TESTS)
  enable_testing()
  add_subdirectory(test)
endif()
