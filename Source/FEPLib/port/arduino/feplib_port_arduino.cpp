/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    feplib_port_arduino.cpp
 * @brief   FEPLib port for the Arduino framework.
 *
 * @author  Dimitrije Lilic, Haris Turkmanovic
 */

#if defined(ARDUINO) /* allows library.json to list this file for every PlatformIO framework */

#include "feplib_port_arduino.h"

static feplib_status_t prv_init(void *ctx)
{
    feplib_arduino_t *hw = static_cast<feplib_arduino_t *>(ctx);
    if ((hw == nullptr) || (hw->serial == nullptr))
    {
        return FEPLIB_ERR_PARAM;
    }
    pinMode(hw->sync_pin, OUTPUT);
    return FEPLIB_OK;
}

static feplib_status_t prv_write(void *ctx, const uint8_t *data, size_t len)
{
    feplib_arduino_t *hw = static_cast<feplib_arduino_t *>(ctx);
    return (hw->serial->write(data, len) == len) ? FEPLIB_OK : FEPLIB_ERR_IO;
}

static feplib_status_t prv_read(void *ctx, uint8_t *byte, uint32_t timeout_ms)
{
    feplib_arduino_t *hw    = static_cast<feplib_arduino_t *>(ctx);
    const uint32_t    start = millis();

    do
    {
        int c = hw->serial->read();
        if (c >= 0)
        {
            *byte = static_cast<uint8_t>(c);
            return FEPLIB_OK;
        }
        yield();
    } while ((uint32_t)(millis() - start) < timeout_ms);

    return FEPLIB_ERR_TIMEOUT;
}

static feplib_status_t prv_sync_set(void *ctx, uint8_t level)
{
    feplib_arduino_t *hw = static_cast<feplib_arduino_t *>(ctx);
    digitalWrite(hw->sync_pin, (level != 0u) ? HIGH : LOW);
    return FEPLIB_OK;
}

extern "C" const feplib_port_t feplib_port_arduino = { prv_init, prv_write, prv_read, prv_sync_set };

#endif /* ARDUINO */
