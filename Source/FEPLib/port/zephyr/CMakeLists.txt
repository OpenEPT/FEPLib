# SPDX-License-Identifier: Apache-2.0
# OpenEPT FEPLib - Zephyr module build (referenced from zephyr/module.yml at the repository root)

if(CONFIG_FEPLIB)
  set(FEPLIB_ROOT ${CMAKE_CURRENT_LIST_DIR}/../..)

  zephyr_include_directories(${FEPLIB_ROOT}/include)
  zephyr_include_directories_ifdef(CONFIG_FEPLIB_ZEPHYR_PORT ${CMAKE_CURRENT_LIST_DIR})
  zephyr_include_directories_ifdef(CONFIG_FEPLIB_LEGACY_API ${FEPLIB_ROOT}/compat)

  zephyr_library_named(feplib)
  zephyr_library_sources(${FEPLIB_ROOT}/src/feplib.c)
  zephyr_library_sources_ifdef(CONFIG_FEPLIB_ZEPHYR_PORT ${CMAKE_CURRENT_LIST_DIR}/feplib_port_zephyr.c)
  zephyr_library_sources_ifdef(CONFIG_FEPLIB_PM_STATE_MARKERS ${CMAKE_CURRENT_LIST_DIR}/feplib_pm_zephyr.c)
  zephyr_library_sources_ifdef(CONFIG_FEPLIB_LEGACY_API ${FEPLIB_ROOT}/compat/openept_ed.c)
endif()
