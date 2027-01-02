/* SPDX-License-Identifier: Apache-2.0 */
// ESP8266 WiFi flavor vs. current consumption demo.
//
// Every stage connects to the AP with one WiFi configuration, then runs the
// same three windows so the current traces can be compared directly:
//
//   IDLE   connected, no traffic
//   PACED  one 1400 byte UDP packet every 40 ms (same job in every stage)
//   BURST  UDP packets as fast as the radio accepts them
//
// Energy points mark the start and end of every segment:
//
//   Program Start
//     802.11b 1 Mbps Start
//       Connect, Idle, Paced, Burst    each with its own Start / End
//     802.11b 1 Mbps End
//     802.11b 11 Mbps Start ...
//     WiFi off                         a single segment, no steps
//   Program End
//
// The OpenEPT Data Analyzer pairs "<name> Start" with the next "<name> End" and
// nests the segments by time, so an inner segment must end before its outer one.
//
// The UDP packets go to the gateway's discard port; no server is needed.
//
// Wiring (ESP-12E -> OpenEPT probe, J9):
//   TX (GPIO1) -> RX,  RX (GPIO3) <- TX,  GPIO5 -> SYNC,  GND - GND
//
// Serial belongs to the probe link: use logInfo(), never Serial.print().

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <WiFiUdp.h>

extern "C" {
#include "user_interface.h"
}

#include "feplib.h"
#include "feplib_port_arduino.h"
#include "secrets.h"

static const uint8_t SYNC_PIN = 5; // GPIO5 (D1 on NodeMCU)

static const uint32_t CONNECT_TIMEOUT_MS = 20000;
static const uint32_t IDLE_MS = 6000;
// The SDK starts automatic sleep only 7-8 s after connecting, so the sleep
// stages wait before measuring and then use a longer idle window.
static const uint32_t SLEEP_SETTLE_MS = 12000;
static const uint32_t SLEEP_IDLE_MS = 15000;
static const uint32_t PACED_MS = 5000;
static const uint32_t PACED_INTERVAL_MS = 40;
static const uint32_t BURST_MS = 3000;
static const uint32_t GAP_MS = 500;

static const uint16_t UDP_PORT = 9; // discard
static const size_t PAYLOAD_SIZE = 1400;
static const float MAX_POWER_DBM = 20.5f;

// 802.11n MCS0, long guard interval, for wifi_set_user_fixed_rate(). The SDK header
// lists only the 802.11g codes; this one is from the rate table inside the SDK library.
static const uint8_t PHY_RATE_MCS0_LGI = 0x10;

struct Stage {
  const char *name;   // energy point name; no commas, the GUI saves points as CSV
  WiFiPhyMode_t phy;
  uint8_t limitTable; // RC_LIMIT_11x, must match phy
  uint8_t rate;       // index in the matching RATE_11x_ID enum
  float powerDbm;     // upper limit, the PHY may use less at high rates
  WiFiSleepType_t sleep;
};

static const Stage STAGES[] = {
  // PHY rate: slow = long range and long airtime, fast = the opposite
  {"802.11b 1 Mbps",           WIFI_PHY_MODE_11B, RC_LIMIT_11B, RATE_11B_B1M,  MAX_POWER_DBM, WIFI_NONE_SLEEP},
  {"802.11b 11 Mbps",          WIFI_PHY_MODE_11B, RC_LIMIT_11B, RATE_11B_B11M, MAX_POWER_DBM, WIFI_NONE_SLEEP},
  {"802.11g 6 Mbps",           WIFI_PHY_MODE_11G, RC_LIMIT_11G, RATE_11G_G6M,  MAX_POWER_DBM, WIFI_NONE_SLEEP},
  {"802.11g 54 Mbps",          WIFI_PHY_MODE_11G, RC_LIMIT_11G, RATE_11G_G54M, MAX_POWER_DBM, WIFI_NONE_SLEEP},
  {"802.11n MCS0 6.5 Mbps",    WIFI_PHY_MODE_11N, RC_LIMIT_11N, RATE_11N_MCS0, MAX_POWER_DBM, WIFI_NONE_SLEEP},
  {"802.11n MCS7 65 Mbps",     WIFI_PHY_MODE_11N, RC_LIMIT_11N, RATE_11N_MCS7, MAX_POWER_DBM, WIFI_NONE_SLEEP},
  // TX power: compare with the MCS7 stage above
  {"802.11n MCS7 max 10 dBm",  WIFI_PHY_MODE_11N, RC_LIMIT_11N, RATE_11N_MCS7, 10.0f,         WIFI_NONE_SLEEP},
  {"802.11n MCS7 max 0 dBm",   WIFI_PHY_MODE_11N, RC_LIMIT_11N, RATE_11N_MCS7, 0.0f,          WIFI_NONE_SLEEP},
  // Power save: compare with the MCS7 stage above, mainly the IDLE window
  {"802.11n MCS7 modem sleep", WIFI_PHY_MODE_11N, RC_LIMIT_11N, RATE_11N_MCS7, MAX_POWER_DBM, WIFI_MODEM_SLEEP},
  {"802.11n MCS7 light sleep", WIFI_PHY_MODE_11N, RC_LIMIT_11N, RATE_11N_MCS7, MAX_POWER_DBM, WIFI_LIGHT_SLEEP},
};
static const size_t STAGE_COUNT = sizeof(STAGES) / sizeof(STAGES[0]);

static feplib_arduino_t fepHw = {&Serial, SYNC_PIN};
static const feplib_cfg_t fepCfg = {&feplib_port_arduino, &fepHw, nullptr, nullptr};
static feplib_t fep;

static WiFiUDP udp;
static uint8_t payload[PAYLOAD_SIZE];

// Text for the OpenEPT GUI log. Call it only outside the measured steps.
static void logInfo(const char *format, ...) __attribute__((format(printf, 1, 2)));
static void logInfo(const char *format, ...) {
  char text[FEPLIB_CFG_MAX_PAYLOAD_LEN + 1];
  va_list args;
  va_start(args, format);
  vsnprintf(text, sizeof(text), format, args);
  va_end(args);
  feplib_info(&fep, text);
  Serial.flush();
}

// Energy point. The SYNC edge is the timestamp; the name follows over UART and
// takes about 1 ms. flush() makes sure it is out before a light sleep can start.
static void energyPoint(const char *name, const char *edge) {
  char text[48];
  snprintf(text, sizeof(text), "%s %s", name, edge);
  feplib_ep(&fep, text);
  Serial.flush();
}

static bool sendPacket() {
  return udp.beginPacket(WiFi.gatewayIP(), UDP_PORT)
      && udp.write(payload, PAYLOAD_SIZE) == PAYLOAD_SIZE
      && udp.endPacket();
}

static void runIdle(size_t stage, uint32_t durationMs) {
  energyPoint("Idle", "Start");
  delay(durationMs);
  energyPoint("Idle", "End");
  logInfo("S%u idle: RSSI %d dBm", stage, WiFi.RSSI());
}

static void runPaced(size_t stage) {
  const uint32_t total = PACED_MS / PACED_INTERVAL_MS;
  uint32_t accepted = 0;

  energyPoint("Paced", "Start");
  uint32_t next = millis();
  for (uint32_t i = 0; i < total; i++) {
    if (sendPacket()) accepted++;
    next += PACED_INTERVAL_MS;
    const int32_t wait = (int32_t)(next - millis());
    delay(wait > 0 ? wait : 0);
  }
  energyPoint("Paced", "End");
  logInfo("S%u paced: %u/%u packets queued", stage, accepted, total);
}

static void runBurst(size_t stage) {
  uint32_t accepted = 0;

  energyPoint("Burst", "Start");
  const uint32_t start = millis();
  while (millis() - start < BURST_MS) {
    if (sendPacket()) {
      accepted++;
      yield();
    } else {
      delay(1); // TX queue full, let the radio drain it
    }
  }
  const uint32_t elapsed = millis() - start;
  energyPoint("Burst", "End");
  // Counts packets accepted by the WiFi stack, not packets confirmed by the AP.
  logInfo("S%u burst: %u packets queued, ~%.2f Mbps", stage, accepted,
          accepted * PAYLOAD_SIZE * 8.0f / (elapsed * 1000.0f));
}

static bool waitForConnection() {
  const uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - start > CONNECT_TIMEOUT_MS) return false;
    delay(50);
  }
  return true;
}

static bool connectStage(size_t stage, const Stage &s) {
  wifi_set_user_fixed_rate(FIXED_RATE_MASK_NONE, 0); // may be left from the last stage
  udp.stop();
  WiFi.disconnect();
  delay(200);

  // Connect at full power; the stage's own TX power is applied later.
  bool ok = WiFi.setSleepMode(s.sleep);
  WiFi.setOutputPower(MAX_POWER_DBM);
  ok &= WiFi.setPhyMode(s.phy);
  // Same max and min pins the first attempt of every frame to one rate.
  // Retransmissions may still use lower rates.
  ok &= wifi_set_user_rate_limit(s.limitTable, STATION_IF, s.rate, s.rate);
  ok &= wifi_set_user_limit_rate_mask(LIMIT_RATE_MASK_STA);
  if (!ok) {
    logInfo("S%u SKIPPED: SDK rejected the configuration", stage);
    return false;
  }

  energyPoint("Connect", "Start");
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  const bool connected = waitForConnection();
  energyPoint("Connect", "End");
  if (!connected) {
    logInfo("S%u SKIPPED: no connection (status %d), AP may not allow this mode",
            stage, WiFi.status());
    return false;
  }

  // The rate limit above had no effect for MCS0 in our test, so fix the rate instead.
  // This also applies to retransmissions. Set it only now: it overrides the rate of
  // every frame, including those that join the network.
  if (s.limitTable == RC_LIMIT_11N && s.rate == RATE_11N_MCS0
      && wifi_set_user_fixed_rate(FIXED_RATE_MASK_STA, PHY_RATE_MCS0_LGI) != 0) {
    logInfo("S%u SKIPPED: SDK rejected the fixed rate", stage);
    return false;
  }

  udp.begin(UDP_PORT);
  sendPacket(); // resolves the gateway's MAC address before measuring
  delay(500);

  WiFi.setOutputPower(s.powerDbm);
  return true;
}

static void runSteps(size_t stage, const Stage &s) {
  if (!connectStage(stage, s)) return;

  const bool sleeps = s.sleep != WIFI_NONE_SLEEP;
  delay(sleeps ? SLEEP_SETTLE_MS : GAP_MS);
  runIdle(stage, sleeps ? SLEEP_IDLE_MS : IDLE_MS);
  delay(GAP_MS);
  runPaced(stage);
  delay(GAP_MS);
  runBurst(stage);
  delay(GAP_MS);

  if (WiFi.status() != WL_CONNECTED) {
    logInfo("S%u WARNING: connection lost, ignore this stage", stage);
  }
}

// The stage's End is sent even if it was skipped, so the nesting stays intact.
static void runStage(size_t stage, const Stage &s) {
  logInfo("S%u = %s", stage, s.name);
  energyPoint(s.name, "Start");
  runSteps(stage, s);
  energyPoint(s.name, "End");
}

// Radio off, CPU running. The connection is lost.
static void runRadioOff(size_t stage) {
  logInfo("S%u = WiFi off", stage);
  WiFi.forceSleepBegin();
  delay(GAP_MS);
  energyPoint("WiFi off", "Start");
  delay(IDLE_MS);
  energyPoint("WiFi off", "End");
}

// Reports why the board last restarted, so a crash shows up in the GUI log.
static void logResetReason() {
  const rst_info *info = ESP.getResetInfoPtr();
  logInfo("Boot: %s", ESP.getResetReason().c_str());
  if (info->reason == REASON_EXCEPTION_RST || info->reason == REASON_SOFT_WDT_RST) {
    logInfo("Crash: exc %u epc1 %08x epc2 %08x epc3 %08x addr %08x", info->exccause,
            info->epc1, info->epc2, info->epc3, info->excvaddr);
  }
}

void setup() {
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  memset(payload, 0xA5, sizeof(payload));

  Serial.begin(115200);
  feplib_init(&fep, &fepCfg);
  feplib_start(&fep); // blocks until the probe answers
  logResetReason();
  energyPoint("Program", "Start"); // points work only after feplib_init()

  for (size_t i = 0; i < STAGE_COUNT; i++) {
    runStage(i + 1, STAGES[i]);
  }

  WiFi.setSleepMode(WIFI_NONE_SLEEP); // stay awake to receive the probe's reply
  runRadioOff(STAGE_COUNT + 1);
  logInfo("Done. Now in deep sleep, reset the board to run again.");
  energyPoint("Program", "End");
  feplib_stop(&fep);
  ESP.deepSleep(0); // sleeps until RST; it cannot send an energy point any more
}

void loop() {
  delay(1000);
}
