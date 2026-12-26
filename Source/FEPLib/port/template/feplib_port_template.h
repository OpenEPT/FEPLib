/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    feplib_port_template.h
 * @brief   Starting point for a new FEPLib hardware port.
 */

#ifndef FEPLIB_PORT_TEMPLATE_H_
#define FEPLIB_PORT_TEMPLATE_H_

#include "feplib.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Port context: everything the port needs to reach the hardware. */
typedef struct
{
    void    *uart;      /**< TODO: UART handle / instance */
    uint32_t sync_pin;  /**< TODO: SYNC GPIO identifier */
} feplib_port_template_t;

/** @brief Port table; pass with a feplib_port_template_t as cfg.port / cfg.port_ctx. */
extern const feplib_port_t feplib_port_template;

#ifdef __cplusplus
}
#endif

#endif /* FEPLIB_PORT_TEMPLATE_H_ */
