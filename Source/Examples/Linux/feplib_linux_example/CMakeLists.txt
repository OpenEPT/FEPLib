# SPDX-License-Identifier: Apache-2.0
# FEPLib Linux example
#
#   cmake -S . -B build && cmake --build build
#   ./build/feplib_linux_example /dev/ttyUSB0 rts

cmake_minimum_required(VERSION 3.16)
project(feplib_linux_example LANGUAGES C)

add_subdirectory(../../../FEPLib feplib)

add_executable(feplib_linux_example main.c)
set_target_properties(feplib_linux_example PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON)
target_link_libraries(feplib_linux_example PRIVATE feplib::port_linux)
