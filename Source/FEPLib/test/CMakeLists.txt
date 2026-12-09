# SPDX-License-Identifier: Apache-2.0
# FEPLib host unit tests. Each executable compiles the core itself so it can use its own
# FEPLIB_CFG_* configuration.

function(feplib_test name)
  add_executable(${name} ${ARGN} mock_port.c ${PROJECT_SOURCE_DIR}/src/feplib.c)
  target_include_directories(${name} PRIVATE
    ${PROJECT_SOURCE_DIR}/include ${PROJECT_SOURCE_DIR}/compat ${CMAKE_CURRENT_SOURCE_DIR})
  set_target_properties(${name} PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON)
  if(MSVC)
    target_compile_options(${name} PRIVATE /W4 /WX)
    target_compile_definitions(${name} PRIVATE _CRT_SECURE_NO_WARNINGS)
  else()
    target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Werror)
  endif()
  add_test(NAME ${name} COMMAND ${name})
endfunction()

# Default configuration: frame buffered in RAM, retry START/STOP forever.
feplib_test(test_feplib_default test_feplib.c)

# Unbuffered frames (3 writes) and a bounded handshake.
feplib_test(test_feplib_unbuffered test_feplib.c)
target_compile_definitions(test_feplib_unbuffered PRIVATE
  FEPLIB_CFG_TX_BUFFER=0 FEPLIB_CFG_HANDSHAKE_ATTEMPTS=3)

# 1.x OpenEPT_ED_* compatibility layer.
feplib_test(test_legacy test_legacy.c ${PROJECT_SOURCE_DIR}/compat/openept_ed.c)
