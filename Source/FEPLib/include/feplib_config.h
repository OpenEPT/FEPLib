/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    feplib_config.h
 * @brief   Compile-time configuration of the OpenEPT Firmware Energy Profiling Library.
 *
 * Every option has a default and can be overridden in one of three ways:
 *  1. Define it on the compiler command line (e.g. -DFEPLIB_CFG_MAX_PAYLOAD_LEN=64).
 *  2. Put the overrides in your own header and pass its name with
 *     -DFEPLIB_USER_CONFIG_FILE=\"my_feplib_config.h\" (CMake: FEPLIB_USER_CONFIG_FILE).
 *  3. On Zephyr, set the matching CONFIG_FEPLIB_* Kconfig symbol in prj.conf.
 *
 * @author  Dimitrije Lilic, Haris Turkmanovic
 */

#ifndef FEPLIB_CONFIG_H_
#define FEPLIB_CONFIG_H_

#if defined(FEPLIB_USER_CONFIG_FILE)
#include FEPLIB_USER_CONFIG_FILE
#endif

/* Zephyr: map Kconfig symbols onto library options. */
#if defined(__ZEPHYR__) && defined(CONFIG_FEPLIB)
#  ifndef FEPLIB_CFG_MAX_PAYLOAD_LEN
#    define FEPLIB_CFG_MAX_PAYLOAD_LEN        CONFIG_FEPLIB_MAX_PAYLOAD_LEN
#  endif
#  ifndef FEPLIB_CFG_RESPONSE_TIMEOUT_MS
#    define FEPLIB_CFG_RESPONSE_TIMEOUT_MS    CONFIG_FEPLIB_RESPONSE_TIMEOUT_MS
#  endif
#  ifndef FEPLIB_CFG_HANDSHAKE_ATTEMPTS
#    define FEPLIB_CFG_HANDSHAKE_ATTEMPTS     CONFIG_FEPLIB_HANDSHAKE_ATTEMPTS
#  endif
#  ifndef FEPLIB_CFG_TX_BUFFER
#    if defined(CONFIG_FEPLIB_TX_BUFFER)
#      define FEPLIB_CFG_TX_BUFFER            1
#    else
#      define FEPLIB_CFG_TX_BUFFER            0
#    endif
#  endif
#  ifndef FEPLIB_CFG_ARG_CHECKS
#    if defined(CONFIG_FEPLIB_ARG_CHECKS)
#      define FEPLIB_CFG_ARG_CHECKS           1
#    else
#      define FEPLIB_CFG_ARG_CHECKS           0
#    endif
#  endif
#endif

/**
 * @brief Maximum energy-point / info payload length in bytes (excluding the
 *        "TYPE:" header and the CR terminator).
 *
 * The OpenEPT Energy Profiler Probe stores a whole frame in a 100-byte buffer
 * (CONF_ENERGY_DEBUGGER_MESSAGE_BUFFER_LENGTH), so the largest payload it accepts is 97.
 * Lower it to save RAM when FEPLIB_CFG_TX_BUFFER is enabled.
 */
#ifndef FEPLIB_CFG_MAX_PAYLOAD_LEN
#define FEPLIB_CFG_MAX_PAYLOAD_LEN        97u
#endif

/** @brief How long to wait for each byte of the probe's reply to START/STOP, in milliseconds. */
#ifndef FEPLIB_CFG_RESPONSE_TIMEOUT_MS
#define FEPLIB_CFG_RESPONSE_TIMEOUT_MS    1000u
#endif

/**
 * @brief How many times START/STOP is sent before giving up when the probe does not answer.
 *
 * 0 means retry forever (the 1.x behaviour: the call blocks until the probe is ready).
 */
#ifndef FEPLIB_CFG_HANDSHAKE_ATTEMPTS
#define FEPLIB_CFG_HANDSHAKE_ATTEMPTS     0u
#endif

/** @brief Longest reply line accepted from the probe before it is treated as invalid. */
#ifndef FEPLIB_CFG_MAX_RESPONSE_LEN
#define FEPLIB_CFG_MAX_RESPONSE_LEN       32u
#endif

/**
 * @brief Frame assembly strategy.
 *
 * 1: each frame is assembled in a buffer inside feplib_t and sent with a single
 *    port write() call (fewest driver calls / syscalls; costs MAX_PAYLOAD_LEN + 3 bytes of RAM).
 * 0: each frame is sent with three write() calls (header, payload, terminator) and no buffer.
 */
#ifndef FEPLIB_CFG_TX_BUFFER
#define FEPLIB_CFG_TX_BUFFER              1
#endif

/** @brief Validate API arguments (NULL pointers, lengths, forbidden characters). */
#ifndef FEPLIB_CFG_ARG_CHECKS
#define FEPLIB_CFG_ARG_CHECKS             1
#endif

#if (FEPLIB_CFG_MAX_PAYLOAD_LEN < 1) || (FEPLIB_CFG_MAX_PAYLOAD_LEN > 97)
#error "FEPLIB_CFG_MAX_PAYLOAD_LEN must be in range 1..97 (OpenEPT probe frame buffer limit)"
#endif

#endif /* FEPLIB_CONFIG_H_ */
