#include <Arduino.h>
#include <Wire.h>
#include <avr/wdt.h>
#include "system_config.h"
#include "telemetry.h"
#include "level_estimator.h"

// high->main, main->high, low->main, main->low.
constexpr uint8_t PUMP_PINS[] = {4, 5, 6, 7};
constexpr uint8_t PUMP_ON = LOW, PUMP_OFF = HIGH; // Active-low driver inputs.
volatile uint8_t inbox[FRAME_SIZE];
volatile bool pending = false, badPacket = false;
uint8_t frame[FRAME_SIZE] = {};
bool haveFrame = false, armed = false, exchanging = false, mixing = false;
uint16_t lastSequence = 0;
uint8_t exchangeTank = Config::HIGH_TANK;
uint8_t activeMask = 0;
// -1: drain main, +1: fill main; hold correction until target is reached.
int8_t levelCorrection = 0;
uint32_t lastFresh = 0, lastTick = 0, stopped = 0, usedMs = 0;
const __FlashStringHelper *fault = nullptr;
LevelEstimator levels;

void receiveFrame(int count) {
  if (count != FRAME_SIZE) {
    while (Wire.available()) Wire.read();
    badPacket = true;
    return;
  }
  uint8_t incoming[FRAME_SIZE];
  for (uint8_t i = 0; i < FRAME_SIZE; ++i) incoming[i] = Wire.read();
  if (!validFrame(incoming)) {
    badPacket = true;
    return;
  }
  for (uint8_t i = 0; i < FRAME_SIZE; ++i) inbox[i] = incoming[i];
  pending = true;
}

void setPumps(uint8_t mask) {
  if (mask == activeMask) return;
  // Turn off removed outputs before enabling new ones on a tank change.
  for (uint8_t i = 0; i < 4; ++i) {
    if (!(mask & (1 << i))) digitalWrite(PUMP_PINS[i], PUMP_OFF);
  }
  for (uint8_t i = 0; i < 4; ++i) {
    if (mask & (1 << i)) digitalWrite(PUMP_PINS[i], PUMP_ON);
  }
  activeMask = mask;
  Serial.print(F("PUMPS mask=")); Serial.print(mask, BIN);
  Serial.print(F(" pH*100=")); Serial.print(get16(frame + 5));
  Serial.print(F(" main_mm="));
  if (levels.known(Config::MAIN_TANK)) Serial.println(levels.mm(Config::MAIN_TANK));
  else Serial.println(F("unknown"));
}

void trip(const __FlashStringHelper *reason) {
  setPumps(0);
  armed = false;
  exchanging = false;
  if (fault == nullptr) {
    fault = reason;
    Serial.print(F("FAULT: ")); Serial.println(reason);
  }
}

bool levelsSafe() {
  for (uint8_t i = 0; i < 3; ++i) {
    if (!levels.known(i)) continue;
    uint16_t d = levels.mm(i);
    if (d <= Config::MIN_MM[i] || d >= Config::MAX_MM[i]) return false;
  }
  return true;
}

// Margin must exceed movement during measurement/communication/stop latency.
constexpr uint16_t START_MARGIN_MM = 10;
bool canTransfer(uint8_t source, uint8_t destination) {
  return levels.known(source) && levels.known(destination) &&
         levels.mm(source) <
             Config::MAX_MM[source] - START_MARGIN_MM &&
         levels.mm(destination) >
             Config::MIN_MM[destination] + START_MARGIN_MM;
}

uint8_t transferMask(uint8_t tank, bool intoMain) {
  uint8_t source = intoMain ? tank : Config::MAIN_TANK;
  uint8_t dest = intoMain ? Config::MAIN_TANK : tank;
  if (!canTransfer(source, dest)) return 0;
  return 1 << (tank * 2 + (intoMain ? 0 : 1));
}

void startExchangeIfNeeded(uint16_t ph) {
  if (!exchanging && !mixing &&
      (ph < Config::PH_TARGET - Config::PH_BAND ||
       ph > Config::PH_TARGET + Config::PH_BAND)) {
    exchangeTank = ph < Config::PH_TARGET ? Config::HIGH_TANK
                                          : Config::LOW_TANK;
    exchanging = true;
  }
}

void updateLevels() {
  uint16_t measured[3];
  for (uint8_t i = 0; i < 3; ++i) measured[i] = get16(frame + 7 + 2 * i);
  const LevelMode previous = levels.mode();
  levels.update(measured, frame[4]);
  if (levels.mode() != previous) {
    // Discard any correction inherited from a different measurement mode.
    levelCorrection = 0;
    Serial.print(F("LEVEL mode="));
    switch (levels.mode()) {
      case LevelMode::Measured: Serial.println(F("measured")); break;
      case LevelMode::Estimated: Serial.println(F("estimated")); break;
      case LevelMode::Unavailable: Serial.println(F("unavailable; pH pairs only")); break;
    }
  }
}

void setup() {
  // External pullups keep active-low driver inputs off before setup/during reset.
  wdt_disable();
  for (uint8_t pin : PUMP_PINS) {
    digitalWrite(pin, PUMP_OFF);
    pinMode(pin, OUTPUT);
  }
  Serial.begin(115200);
  Wire.begin(Config::ADDRESS);
  Wire.onReceive(receiveFrame);
  wdt_enable(WDTO_1S);
  Serial.println(F("DISARMED. Verify calibration/limits; a=arm, x=stop."));
}

void loop() {
  wdt_reset();
  const uint32_t now = millis();
  // Budget counts wall time with ANY pump on, not twice for a pump pair.
  if (activeMask != 0) usedMs += now - lastTick;
  lastTick = now;

  bool received = false, bad = false;
  uint8_t incoming[FRAME_SIZE];
  noInterrupts();
  bad = badPacket;
  badPacket = false;
  if (pending) {
    for (uint8_t i = 0; i < FRAME_SIZE; ++i) incoming[i] = inbox[i];
    pending = false;
    received = true;
  }
  interrupts();
  if (bad) trip(F("invalid sensor frame"));
  bool newFrame = false;
  if (received) {
    const uint16_t seq = get16(incoming + 2);
    if (!haveFrame || seq != lastSequence) {
      memcpy(frame, incoming, FRAME_SIZE);
      updateLevels();
      lastSequence = seq;
      lastFresh = now;
      haveFrame = true;
      newFrame = true;
    }
  }
  bool fresh = haveFrame && now - lastFresh < Config::STALE_MS;
  if (armed && !fresh) trip(F("sensor stream stale"));
  if (armed && !levelsSafe()) trip(F("tank outside safe limits"));
  if (armed && usedMs >= Config::SESSION_PUMP_MS)
    trip(F("session pump budget exhausted"));

  if (Serial.available()) {
    const char command = Serial.read();
    if (command == 'x') {
      trip(F("operator stop"));
    } else if (command == 'a' && !armed) {
      if (!bad && fresh && levelsSafe()) {
        fault = nullptr;
        armed = true;
        exchanging = false;
        mixing = false;
        levelCorrection = 0;
        usedMs = 0;
        stopped = now;
        Serial.println(F("ARMED; continuous paired circulation enabled."));
      } else Serial.println(F("ARM rejected: need fresh, valid, safe sensors."));
    }
  }
  if (!armed || !newFrame) return;

  const uint16_t ph = get16(frame + 5);
  if (exchanging &&
      ((exchangeTank == Config::HIGH_TANK && ph >= Config::PH_TARGET) ||
       (exchangeTank == Config::LOW_TANK && ph <= Config::PH_TARGET))) {
    exchanging = false;
    mixing = true;
    stopped = now;
    setPumps(0);
    Serial.println(F("MIXING; pH target reached."));
  }
  if (mixing && now - stopped >= Config::MIX_MS) mixing = false;

  if (levels.mode() == LevelMode::Unavailable) {
    levelCorrection = 0;
    startExchangeIfNeeded(ph);
    // Without enough level information, assume equal flow in the chosen pair.
    // Never start independent level correction in this mode.
    setPumps(exchanging ? uint8_t(0x03 << (exchangeTank * 2)) : 0);
    return;
  }

  const uint16_t mainMm = levels.mm(Config::MAIN_TANK);

  if ((levelCorrection < 0 && mainMm >= Config::MAIN_TARGET_MM) ||
      (levelCorrection > 0 && mainMm <= Config::MAIN_TARGET_MM))
    levelCorrection = 0;
  if (mainMm < Config::MAIN_TARGET_MM - Config::LEVEL_BAND_MM)
    levelCorrection = -1;
  else if (mainMm > Config::MAIN_TARGET_MM + Config::LEVEL_BAND_MM)
    levelCorrection = 1;

  uint8_t mask = 0;
  if (levelCorrection != 0) {
    // Level correction overrides paired circulation, even while mixing.
    const bool intoMain = levelCorrection > 0;
    mask = transferMask(exchangeTank, intoMain);
    if (mask == 0 && !exchanging) {
      const uint8_t otherTank = 1 - exchangeTank;
      mask = transferMask(otherTank, intoMain);
      if (mask != 0) exchangeTank = otherTank;
    }
    if (mask == 0) {
      trip(F("required level correction has no safe path"));
      return;
    }
  } else {
    startExchangeIfNeeded(ph);
    if (exchanging) {
      // Each direction is interlocked independently. Near a reservoir/main
      // limit only the direction that relieves that limit may remain on.
      mask = transferMask(exchangeTank, true) |
             transferMask(exchangeTank, false);
      if (mask == 0) {
        trip(F("required exchange has no safe path"));
        return;
      }
    }
  }
  setPumps(mask);
}
