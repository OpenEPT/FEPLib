# SPDX-License-Identifier: Apache-2.0
# FEPLib Zephyr example
#
#   west build -b apard32690/max32690/m4         Source/Examples/Zephyr/feplib_zephyr_example
#   west build -b nucleo_h755zi_q/stm32h755xx/m7 Source/Examples/Zephyr/feplib_zephyr_example
#   west build -b nucleo_l476rg                  Source/Examples/Zephyr/feplib_zephyr_example
#
# No probe? Add  -- -DFILE_SUFFIX=emulator  (APARD32690, NUCLEO-L476RG) and run
# Scripts/probe_emulator.py.
# See README.md in this folder.
#
# FEPLib is pulled in as a Zephyr module from the repository root (zephyr/module.yml).
# In your own application either do the same, or add FEPLib to your west.yml manifest.

cmake_minimum_required(VERSION 3.20.0)

list(APPEND ZEPHYR_EXTRA_MODULES ${CMAKE_CURRENT_SOURCE_DIR}/../../../..)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(feplib_zephyr_example)

target_sources(app PRIVATE src/main.c)
