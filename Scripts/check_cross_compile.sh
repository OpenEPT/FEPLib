#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Compile-check FEPLib for bare-metal / RTOS targets with arm-none-eabi-gcc.
#
#   Scripts/check_cross_compile.sh                 # core, legacy API, template, STM32 HAL port
#   FREERTOS_DIR=/path/to/FreeRTOS-Kernel \
#     Scripts/check_cross_compile.sh               # + FreeRTOS OS layer (static and dynamic)
#
# Run from anywhere; requires arm-none-eabi-gcc on PATH. Used by CI.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
LIB="$ROOT/Source/FEPLib"
OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT

CC=arm-none-eabi-gcc
STRICT="-std=c99 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Wcast-qual \
        -Wstrict-prototypes -Werror -ffunction-sections -fdata-sections"
M0="-mcpu=cortex-m0plus -mthumb"
M4="-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard"
M7="-mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard"

step() { printf '\n== %s\n' "$*"; }

step "core: Cortex-M0+/M4/M7, default and minimal configurations"
for cpu in "$M0" "$M4" "$M7"; do
  for cfg in "" "-DFEPLIB_CFG_HANDSHAKE_ATTEMPTS=3" "-DFEPLIB_CFG_TX_BUFFER=0 -DFEPLIB_CFG_ARG_CHECKS=0"; do
    # shellcheck disable=SC2086
    $CC $cpu -Os $STRICT $cfg -I"$LIB/include" -c "$LIB/src/feplib.c" -o "$OUT/feplib.o"
  done
done
$CC $M0 -Os $STRICT -I"$LIB/include" -c "$LIB/src/feplib.c" -o "$OUT/feplib.o"
arm-none-eabi-size "$OUT/feplib.o"

step "legacy 1.x API and port template"
$CC $M0 -Os $STRICT -I"$LIB/include" -I"$LIB/compat" -c "$LIB/compat/openept_ed.c" -o "$OUT/legacy.o"
$CC $M0 -Os $STRICT -I"$LIB/include" -I"$LIB/port/template" \
    -c "$LIB/port/template/feplib_port_template.c" -o "$OUT/template.o"

step "STM32 HAL port (STM32H7 HAL from the bare-metal example)"
EX="$ROOT/Source/Examples/BareMetal/NucleoH755ziq_Lib_Example"
HAL="-DSTM32H755xx -DCORE_CM7 -DUSE_HAL_DRIVER -I$EX/CM7/Core/Inc \
     -I$EX/Drivers/STM32H7xx_HAL_Driver/Inc -I$EX/Drivers/CMSIS/Device/ST/STM32H7xx/Include \
     -I$EX/Drivers/CMSIS/Include"
# shellcheck disable=SC2086
$CC $M7 -Os -std=c99 -Wall -Wextra -Werror $HAL -I"$LIB/include" -I"$LIB/port/stm32_hal" \
    -c "$LIB/port/stm32_hal/feplib_port_stm32_hal.c" -o "$OUT/stm32.o"
# shellcheck disable=SC2086
$CC $M7 -Os -std=gnu11 -Wall -Werror $HAL -I"$LIB/include" -I"$LIB/port/stm32_hal" \
    -c "$EX/CM7/Core/Src/main.c" -o "$OUT/example_main.o"

if [ -n "${FREERTOS_DIR:-}" ]; then
  step "FreeRTOS OS layer (static and dynamic allocation)"
  RTOS="-I$LIB/test/freertos -I$FREERTOS_DIR/include -I$FREERTOS_DIR/portable/GCC/ARM_CM4F"
  for alloc in 1 0; do
    # shellcheck disable=SC2086
    $CC $M4 -Os -std=c99 -Wall -Wextra -Werror $RTOS -DconfigSUPPORT_STATIC_ALLOCATION=$alloc \
        -I"$LIB/include" -I"$LIB/port/freertos" \
        -c "$LIB/port/freertos/feplib_os_freertos.c" -o "$OUT/freertos.o"
  done
else
  step "FreeRTOS OS layer: skipped (set FREERTOS_DIR to the FreeRTOS-Kernel directory)"
fi

printf '\nAll cross-compile checks passed.\n'
