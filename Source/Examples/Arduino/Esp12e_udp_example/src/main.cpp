/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    main.cpp
 * @brief   FEPLib example: profile the energy of Wi-Fi UDP transmissions on an ESP-12E.
 *
 * Wiring (ESP-12E -> OpenEPT probe, J9 DUT profiling interface):
 *   TX  (GPIO1)  -> probe RX
 *   RX  (GPIO3)  <- probe TX
 *   GPIO5        -> probe SYNC
 *   GND          -  GND
 *
 * The example alternates between bursts of large and small UDP packets and brackets each
 * burst with energy points, so the OpenEPT GUI shows the energy of each burst type.
 * Serial is dedicated to the probe link: do not print debug text on it.
 */

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <WiFiUdp.h>

#include "feplib.h"
#include "feplib_port_arduino.h"

#ifndef WIFI_SSID
#define WIFI_SSID       "your-ssid"
#endif
#ifndef WIFI_PASSWORD
#define WIFI_PASSWORD   "your-password"
#endif
#ifndef UDP_TARGET_IP
#define UDP_TARGET_IP   "192.168.2.100"
#endif
#ifndef UDP_TARGET_PORT
#define UDP_TARGET_PORT 53615
#endif

#define STATUS_LED_PIN  2
#define SYNC_PIN        5

/* ---- FEPLib instance: Arduino port on Serial + GPIO5, no OS lock (single loop) ---- */
static feplib_arduino_t    fep_hw  = { &Serial, SYNC_PIN };
static const feplib_cfg_t  fep_cfg = { &feplib_port_arduino, &fep_hw, NULL, NULL };
static feplib_t            fep;

static WiFiUDP Udp;
static char    big_payload[1000];
static char    name[48];

enum action_t { ACTION_BIG, ACTION_SMALL };
static action_t current_action = ACTION_BIG;
static unsigned iteration      = 0;
static unsigned session        = 0;

static void send_udp(const char *data, size_t len)
{
    Udp.beginPacket(UDP_TARGET_IP, UDP_TARGET_PORT);
    Udp.write(reinterpret_cast<const uint8_t *>(data), len);
    Udp.endPacket();
}

void setup()
{
    memset(big_payload, 'A', sizeof(big_payload));
    pinMode(STATUS_LED_PIN, OUTPUT);
    digitalWrite(STATUS_LED_PIN, HIGH);

    Serial.begin(115200);
    feplib_init(&fep, &fep_cfg);
    feplib_info(&fep, "Try to start EP link");
    feplib_start(&fep); /* blocks until the probe answers (FEPLIB_CFG_HANDSHAKE_ATTEMPTS = 0) */
    feplib_info(&fep, "EP link started");

    WiFi.persistent(true);
    WiFi.setAutoReconnect(true);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    feplib_info(&fep, "Wi-Fi connecting");
    while (WiFi.status() != WL_CONNECTED)
    {
        delay(500);
    }
    digitalWrite(STATUS_LED_PIN, LOW);

    snprintf(name, sizeof(name), "IP %s", WiFi.localIP().toString().c_str());
    feplib_info(&fep, name);
    snprintf(name, sizeof(name), "Gateway %s", WiFi.gatewayIP().toString().c_str());
    feplib_info(&fep, name);

    Udp.begin(UDP_TARGET_PORT);
}

void loop()
{
    switch (current_action)
    {
        case ACTION_BIG:
            snprintf(name, sizeof(name), "LStart %u", iteration);
            feplib_ep(&fep, name);
            for (int i = 0; i < 10; i++)
            {
                send_udp(big_payload, sizeof(big_payload));
                delay(10);
            }
            snprintf(name, sizeof(name), "LStop %u", iteration);
            feplib_ep(&fep, name);
            break;

        case ACTION_SMALL:
            snprintf(name, sizeof(name), "SStart %u", iteration);
            feplib_ep(&fep, name);
            send_udp("DATA AAA1", 9);
            snprintf(name, sizeof(name), "SStop %u", iteration);
            feplib_ep(&fep, name);
            break;
    }

    digitalWrite(STATUS_LED_PIN, (WiFi.status() == WL_CONNECTED) ? LOW : HIGH);
    iteration++;

    if (iteration % 5u == 0u)
    {
        /* Switch burst type and restart the EP link to show session handling. */
        current_action = (current_action == ACTION_BIG) ? ACTION_SMALL : ACTION_BIG;
        feplib_info(&fep, "Try to stop EP link");
        snprintf(name, sizeof(name), "STOP %u", session);
        feplib_ep(&fep, name);
        feplib_stop(&fep);
        delay(3000);

        feplib_info(&fep, "Try to establish EP link");
        feplib_start(&fep);
        session++;
        snprintf(name, sizeof(name), "START %u", session);
        feplib_ep(&fep, name);
    }
    else
    {
        delay(1000);
    }
}
