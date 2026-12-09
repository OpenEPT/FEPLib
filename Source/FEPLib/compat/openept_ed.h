/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    openept_ed.h
 * @brief   FEPLib 1.x compatibility API (OpenEPT_ED_*).
 *
 * Lets code written for FEPLib 1.x build unchanged on top of the 2.x core: the
 * application keeps implementing the OpenEPT_ED_Platform_* functions and calling
 * OpenEPT_ED_*. New code should use feplib.h and a port from Source/FEPLib/port.
 *
 * Differences from 1.x:
 *  - OpenEPT_ED_Platform_SyncToogle() is no longer called; the library tracks the
 *    SYNC level itself and calls SyncUp()/SyncDown().
 *  - Names longer than FEPLIB_CFG_MAX_PAYLOAD_LEN or containing a carriage return are rejected.
 *
 * @author  Dimitrije Lilic, Haris Turkmanovic
 */

#ifndef OPENEPT_ED_H_
#define OPENEPT_ED_H_

#include <stdint.h>
#include "feplib.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OPEN_EPT_STATUS_OK      0
#define OPEN_EPT_STATUS_ERROR   1

/* Implemented by the application (same as 1.x). Return 0 on success. */
int OpenEPT_ED_Platform_Init(void);
int OpenEPT_ED_Platform_Send(char character);
int OpenEPT_ED_Platform_Read(char *character);
int OpenEPT_ED_Platform_SyncUp(void);
int OpenEPT_ED_Platform_SyncDown(void);

/* Provided by FEPLib. Return OPEN_EPT_STATUS_OK or OPEN_EPT_STATUS_ERROR. */
int OpenEPT_ED_Init(void);
int OpenEPT_ED_Start(void);
int OpenEPT_ED_Stop(void);
int OpenEPT_ED_SetEPFast(uint8_t *epName, uint32_t epNameSize);
int OpenEPT_ED_Record(void);
int OpenEPT_ED_SendEPName(uint8_t *epName, uint32_t epNameSize);
int OpenEPT_ED_SendInfo(const char *message);

/** @brief The feplib_t instance behind the 1.x API, for mixing in 2.x calls. */
feplib_t *OpenEPT_ED_Instance(void);

#ifdef __cplusplus
}
#endif

#endif /* OPENEPT_ED_H_ */
