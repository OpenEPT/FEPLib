# SPDX-License-Identifier: Apache-2.0
# FEPLib power phases (NUCLEO-L476RG)
#
#   west build -b nucleo_l476rg Source/Examples/Zephyr/feplib_power_phases
#
# See README.md in this folder.

cmake_minimum_required(VERSION 3.20.0)

list(APPEND ZEPHYR_EXTRA_MODULES ${CMAKE_CURRENT_SOURCE_DIR}/../../../..)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(feplib_power_phases)

target_sources(app PRIVATE src/main.c)
