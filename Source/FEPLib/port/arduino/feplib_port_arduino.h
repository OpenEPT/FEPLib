/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    feplib_port_arduino.h
 * @brief   FEPLib port for the Arduino framework (ESP8266, ESP32, AVR, SAMD, RP2040, ...).
 *
 * Uses any Arduino Stream (HardwareSerial, SoftwareSerial, ...) and a digital pin for SYNC.
 * Call begin() on the serial port (115200 8N1) before feplib_init().
 *
 * On ESP32 (FreeRTOS underneath) pair it with port/freertos if several tasks use FEPLib.
 *
 * @code
 *   static feplib_arduino_t fep_hw  = { &Serial, 5 };
 *   static const feplib_cfg_t fep_cfg = { &feplib_port_arduino, &fep_hw, NULL, NULL };
 * @endcode
 *
 * @author  Dimitrije Lilic, Haris Turkmanovic
 */

#ifndef FEPLIB_PORT_ARDUINO_H_
#define FEPLIB_PORT_ARDUINO_H_

#include <Arduino.h>
#include "feplib.h"

/** @brief Arduino port context. */
typedef struct
{
    Stream *serial;   /**< Serial stream connected to the probe (already begun) */
    uint8_t sync_pin; /**< Digital pin wired to the probe's SYNC input */
} feplib_arduino_t;

extern "C" const feplib_port_t feplib_port_arduino;

#endif /* FEPLIB_PORT_ARDUINO_H_ */
