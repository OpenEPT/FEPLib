/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    feplib_port_linux.h
 * @brief   FEPLib port and OS layer for Linux (embedded Linux SBCs and PCs).
 *
 * Serial: any tty (/dev/ttyS*, /dev/ttyAMA*, /dev/ttyUSB*, ...) in raw mode.
 * SYNC, one of:
 *  - FEPLIB_LINUX_SYNC_GPIO : a GPIO line through the GPIO character device
 *                             (/dev/gpiochipN, kernel >= 5.10, no libgpiod needed);
 *  - FEPLIB_LINUX_SYNC_RTS  : the RTS modem line of the tty (e.g. a USB-UART adapter);
 *  - FEPLIB_LINUX_SYNC_DTR  : the DTR modem line of the tty;
 *  - FEPLIB_LINUX_SYNC_NONE : no SYNC (info messages / link control only).
 * The probe timestamps both edges, so the inverted polarity of RTS/DTR does not matter.
 *
 * OS layer: pthread mutex (feplib_os_posix), for multi-threaded applications.
 *
 * @code
 *   static feplib_linux_t     fep_hw = { "/dev/ttyUSB0", 115200, FEPLIB_LINUX_SYNC_RTS, NULL, 0 };
 *   static feplib_posix_os_t  fep_os;
 *   static const feplib_cfg_t fep_cfg = { &feplib_port_linux, &fep_hw, &feplib_os_posix, &fep_os };
 *   ...
 *   feplib_port_linux_close(&fep_hw);
 * @endcode
 *
 * @author  Dimitrije Lilic, Haris Turkmanovic
 */

#ifndef FEPLIB_PORT_LINUX_H_
#define FEPLIB_PORT_LINUX_H_

#include <pthread.h>
#include "feplib.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Where the SYNC signal is generated. */
typedef enum
{
    FEPLIB_LINUX_SYNC_NONE = 0,
    FEPLIB_LINUX_SYNC_GPIO,
    FEPLIB_LINUX_SYNC_RTS,
    FEPLIB_LINUX_SYNC_DTR
} feplib_linux_sync_t;

/** @brief Linux port context. Fill in the first five members; the rest is private. */
typedef struct
{
    const char         *tty;        /**< Serial device, e.g. "/dev/ttyUSB0" */
    uint32_t            baud;       /**< Baud rate (probe default: 115200) */
    feplib_linux_sync_t sync_mode;  /**< SYNC source */
    const char         *gpiochip;   /**< GPIO chip for FEPLIB_LINUX_SYNC_GPIO, e.g. "/dev/gpiochip0" */
    unsigned int        gpio_line;  /**< GPIO line offset on @c gpiochip */

    int                 tty_fd;     /**< private */
    int                 gpio_fd;    /**< private */
    uint8_t             is_open;    /**< private */
} feplib_linux_t;

/** @brief pthread OS context. Zero-initialize; set up by feplib_init(). */
typedef struct
{
    pthread_mutex_t mutex;
} feplib_posix_os_t;

extern const feplib_port_t feplib_port_linux;
extern const feplib_os_t   feplib_os_posix;

/** @brief Release the tty and GPIO line opened by feplib_init(). */
void feplib_port_linux_close(feplib_linux_t *hw);

#ifdef __cplusplus
}
#endif

#endif /* FEPLIB_PORT_LINUX_H_ */
