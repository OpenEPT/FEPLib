# SPDX-License-Identifier: Apache-2.0
# FEPLib Zephyr port tests: the real Zephyr port and k_mutex OS layer, talking to a probe
# emulator through an emulated UART (zephyr,uart-emul) and SYNC on an emulated GPIO.
# No probe and no wiring needed; runs on native_sim and on real boards.
#
#   west twister -T Source/FEPLib/test/zephyr -p native_sim/native/64
#   west build -b apard32690/max32690/m4 Source/FEPLib/test/zephyr && west flash

cmake_minimum_required(VERSION 3.20.0)

list(APPEND ZEPHYR_EXTRA_MODULES ${CMAKE_CURRENT_SOURCE_DIR}/../../../..)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(feplib_zephyr_tests)

target_sources(app PRIVATE src/main.c)
