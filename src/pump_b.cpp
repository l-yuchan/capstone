#include <Arduino.h>
#include <Wire.h>
#include <avr/wdt.h>
#include <EEPROM.h>
#include "ph_schedule.h"
#include "local_clock.h"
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
// Preserve the last accepted sequence for diagnosis even after invalid input.
bool everAcceptedFrame = false;
uint16_t lastSequence = 0;
uint8_t exchangeTank = Config::HIGH_TANK;
uint8_t activeMask = 0;
// -1: drain main, +1: fill main; hold correction until target is reached.
int8_t levelCorrection = 0;
uint32_t lastFresh = 0, lastTick = 0, stopped = 0, usedMs = 0;
uint32_t lastI2cRecovery = 0;
LocalClock localClock;
bool operatorStopped = false, healthy = false;
uint32_t healthySince = 0, lastArmCheck = 0, lastLog = 0, retrySince = 0;
uint32_t uptimeSeconds = 0, uptimeRemainder = 0;
uint32_t pumpMinutes[61] = {}, minuteAt = 0, hourlyUsed = 0;
uint8_t minuteIndex = 0;
uint16_t target = 0;
const __FlashStringHelper *fault = nullptr;
LevelEstimator levels;

// Disable watchdog before C++ initialization, including after a watchdog reset.
void earlyWatchdogOff() __attribute__((naked, section(".init3")));
void earlyWatchdogOff() { MCUSR = 0; wdt_disable(); }

void prefix(const __FlashStringHelper *event) {
  Serial.print(F("[up=")); Serial.print(uptimeSeconds);
  Serial.print(F("s time="));
  if (localClock.valid()) {
    localClock.update(millis());
    const uint32_t t = localClock.seconds();
    const uint8_t h = t / 3600, m = t / 60 % 60, sec = t % 60;
    if (h < 10) Serial.print('0');
    Serial.print(h); Serial.print(':');
    if (m < 10) Serial.print('0');
    Serial.print(m); Serial.print(':');
    if (sec < 10) Serial.print('0');
    Serial.print(sec);
  } else Serial.print(F("UNKNOWN"));
  Serial.print(F("] ")); Serial.print(event); Serial.print(' ');
}

void printPh(uint16_t value) {
  Serial.print(value / 1000); Serial.print('.');
  if (value % 1000 < 100) Serial.print('0');
  if (value % 1000 < 10) Serial.print('0');
  Serial.print(value % 1000);
}

void status() {
  prefix(F("STATUS"));
  Serial.print(operatorStopped ? F("STOPPED") : armed ? F("ARMED") : F("WAIT"));
  Serial.print(F(" reason=")); Serial.print(fault ? fault : F("none"));
  Serial.print(F(" pH="));
  if (haveFrame) printPh(get16(frame + 5) * 10); else Serial.print(F("unknown"));
  Serial.print(F(" target="));
  if (localClock.valid()) printPh(target); else Serial.print(F("unknown"));
  Serial.print(F(" mm[high,low,main]="));
  for (uint8_t i = 0; i < 3; ++i) {
    if (levels.known(i)) Serial.print(levels.mm(i));
    else Serial.print(F("unknown"));
    Serial.print(i == 2 ? ' ' : ',');
  }
  const uint32_t sensorAge = uint32_t(millis() - lastFresh);
  Serial.print(F("rx_seq="));
  if (everAcceptedFrame) Serial.print(lastSequence); else Serial.print(F("none"));
  Serial.print(F(" sensor="));
  if (!everAcceptedFrame) Serial.print(F("none"));
  else if (!haveFrame) Serial.print(F("invalid"));
  else if (sensorAge >= Config::STALE_MS) Serial.print(F("stale"));
  else Serial.print(F("fresh"));
  Serial.print(F(" sensor_age_ms="));
  if (everAcceptedFrame) Serial.print(sensorAge); else Serial.print(F("unknown"));
  Serial.print(F(" pump_s[burst,hour]=")); Serial.print(usedMs / 1000);
  Serial.print(','); Serial.println(hourlyUsed / 1000);
}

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
  prefix(F("PUMPS"));
  Serial.print(F("ON="));
  if (!mask) Serial.print(F("none"));
  if (mask & 1) Serial.print(F(" high->main"));
  if (mask & 2) Serial.print(F(" main->high"));
  if (mask & 4) Serial.print(F(" low->main"));
  if (mask & 8) Serial.print(F(" main->low"));
  Serial.println();
}

// Pause outputs immediately but retain automatic recovery eligibility.
void trip(const __FlashStringHelper *reason) {
  setPumps(0);
  if (armed) retrySince = millis();
  armed = false;
  exchanging = false;
  mixing = false;
  levelCorrection = 0;
  healthy = false;
  if (fault != reason) {
    fault = reason;
    retrySince = millis();
    prefix(F("WAIT")); Serial.println(reason);
  }
}

// Reinitialize only the slave interface: retain clock, stop latch and pump budgets.
void recoverI2c(uint32_t now) {
  // Recovery runs after trip(), with every pump output already off.
  noInterrupts();
  Wire.end();
  pending = false;
  badPacket = false;
  Wire.begin(Config::ADDRESS);
  Wire.onReceive(receiveFrame);
  interrupts();
  lastI2cRecovery = now;
  // Do not refresh lastFresh or forget lastSequence: replay is still stale.
  prefix(F("I2C")); Serial.println(F("sensor timeout; slave receiver reinitialized"));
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
      (ph < target - Config::PH_BAND ||
       ph > target + Config::PH_BAND)) {
    exchangeTank = ph < target ? Config::HIGH_TANK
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
    prefix(F("LEVEL")); Serial.print(F("mode="));
    switch (levels.mode()) {
      case LevelMode::Measured: Serial.println(F("measured")); break;
      case LevelMode::Estimated: Serial.println(F("estimated")); break;
      case LevelMode::Unavailable: Serial.println(F("unavailable; pH pairs only")); break;
    }
  }
}

// Fixed-size nonblocking local-time command: tHH:MM:SS followed by LF/CR/CRLF.
char timeInput[8];
uint8_t timeLength = 0;
bool enteringTime = false;
uint32_t timeInputAt = 0;
void logTimeInput(const __FlashStringHelper *ending) {
  prefix(F("CLOCK_RX")); Serial.print(F("input=\"t"));
  for (uint8_t i = 0; i < timeLength; ++i) {
    const uint8_t value = uint8_t(timeInput[i]);
    if (value >= 32 && value <= 126) Serial.print(char(value));
    else { Serial.print(F("<byte:")); Serial.print(value); Serial.print('>'); }
  }
  Serial.print(F("\" chars=")); Serial.print(timeLength);
  Serial.print(F(" end=")); Serial.println(ending);
}

void timeCharacter(char c) {
  if (c == '\b' || c == 0x7f) {
    if (timeLength) --timeLength;
    return;
  }
  if (c == '\n' || c == '\r') {
    logTimeInput(c == '\n' ? F("LF") : F("CR"));
    enteringTime = false;
    bool valid = timeLength == 8;
    for (uint8_t i = 0; i < timeLength; ++i) {
      if (i == 2 || i == 5) valid &= timeInput[i] == ':';
      else valid &= timeInput[i] >= '0' && timeInput[i] <= '9';
    }
    if (valid) {
      const uint8_t h = (timeInput[0] - '0') * 10 + timeInput[1] - '0';
      const uint8_t m = (timeInput[3] - '0') * 10 + timeInput[4] - '0';
      const uint8_t sec = (timeInput[6] - '0') * 10 + timeInput[7] - '0';
      valid = h <= 23 && m <= 59 && sec <= 59;
      if (valid) {
        localClock.set(h, m, sec, millis());
        target = targetPh(localClock.seconds());
        prefix(F("CLOCK")); Serial.println(F("time set; millis clock running (reset requires time input)"));
      }
    }
    if (!valid) {
      prefix(F("CLOCK")); Serial.println(F("invalid time; use tHH:MM:SS (00:00:00..23:59:59) + Enter"));
    }
  } else if (timeLength < sizeof(timeInput)) timeInput[timeLength++] = c;
  else {
    logTimeInput(F("overflow; next byte rejected"));
    enteringTime = false;
    prefix(F("CLOCK")); Serial.println(F("command too long"));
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
  localClock.reset();
  target = 0;
  operatorStopped = EEPROM.read(0) == 0x53;
  prefix(F("BOOT")); Serial.println(F("auto recovery; x=latched stop, a=resume auto, ?=status, tHH:MM:SS=set millis clock after boot"));
  if (Config::PH_ONLY) {
    prefix(F("LEVEL")); Serial.println(F("disabled; pH pairs only"));
  }
  status();
}

void loop() {
  wdt_reset();
  const uint32_t now = millis();
  const uint32_t elapsed = now - lastTick;
  lastTick = now;
  uptimeRemainder += elapsed;
  uptimeSeconds += uptimeRemainder / 1000;
  uptimeRemainder %= 1000;
  // Conservative sliding hour: one-minute buckets retained for 60..61 minutes.
  if (uint32_t(now - minuteAt) >= 60000) {
    uint32_t steps = uint32_t(now - minuteAt) / 60000;
    minuteAt += steps * 60000;
    if (steps > 61) steps = 61;
    while (steps--) {
      minuteIndex = (minuteIndex + 1) % 61;
      hourlyUsed -= pumpMinutes[minuteIndex];
      pumpMinutes[minuteIndex] = 0;
    }
  }
  if (activeMask != 0) {
    usedMs += elapsed;
    hourlyUsed += elapsed;
    pumpMinutes[minuteIndex] += elapsed;
  }
  localClock.update(now);
  if (localClock.valid()) target = targetPh(localClock.seconds());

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
  bool newFrame = false;
  if (received) {
    const uint16_t seq = get16(incoming + 2);
    if (!haveFrame || seq != lastSequence) {
      memcpy(frame, incoming, FRAME_SIZE);
      if (!Config::PH_ONLY) updateLevels();
      lastSequence = seq;
      lastFresh = now;
      haveFrame = true;
      everAcceptedFrame = true;
      newFrame = true;
    }
  }
  const bool fresh = haveFrame && uint32_t(now - lastFresh) < Config::STALE_MS;
  if (bad) {
    // A newer good packet must arrive after corruption, not just cached data.
    haveFrame = false;
  }
  const __FlashStringHelper *problem = nullptr;
  if (operatorStopped) problem = F("operator stop (a to resume)");
  else if (bad || !fresh || !haveFrame) problem = F("waiting for valid fresh sensors");
  else if (enteringTime) problem = F("setting local clock");
  else if (!localClock.valid()) problem = F("clock unset; send tHH:MM:SS + Enter");
  else if (!Config::PH_ONLY && !levelsSafe()) problem = F("tank outside safe limits");
  else if (hourlyUsed >= Config::HOURLY_PUMP_MS) problem = F("rolling hour pump limit; cooling down");
  else if (armed && usedMs >= Config::BURST_PUMP_MS) problem = F("burst limit; rest and reassess");
  if (problem) trip(problem);
  // Retry even if no frame has arrived since boot; throttle persistent failures.
  if (!fresh && uint32_t(now - lastFresh) >= Config::STALE_MS &&
      uint32_t(now - lastI2cRecovery) >= Config::STALE_MS) {
    recoverI2c(now);
  }

  if (enteringTime && uint32_t(now - timeInputAt) >= 5000) {
    logTimeInput(F("timeout; missing newline"));
    enteringTime = false;
    prefix(F("CLOCK")); Serial.println(F("input timeout"));
  }
  // Commands never bypass safety checks or reset the rolling pump budget.
  for (uint8_t i = 0; i < 16 && Serial.available(); ++i) {
    const char command = Serial.read();
    if (command == 'x') {
      enteringTime = false;
      operatorStopped = true;
      EEPROM.update(0, 0x53);
      trip(F("operator stop (a to resume)"));
    } else if (enteringTime) {
      timeCharacter(command);
    } else if (command == 't') {
      trip(F("setting local clock"));
      enteringTime = true; timeLength = 0; timeInputAt = now;
    } else if (command == 'a') {
      operatorStopped = false;
      EEPROM.update(0, 0);
      prefix(F("AUTO")); Serial.println(F("resume requested; checking inputs"));
    } else if (command == '?') status();
  }
  if (!armed && !problem && !operatorStopped) {
    if (!healthy) { healthy = true; healthySince = now; }
    if (uint32_t(now - lastArmCheck) >= Config::ARM_CHECK_MS) {
      lastArmCheck = now;
      if (uint32_t(now - healthySince) >= Config::HEALTHY_MS &&
          (!fault || uint32_t(now - retrySince) >= Config::RETRY_MS)) {
        fault = nullptr; armed = true; usedMs = 0;
        exchanging = false; mixing = false; levelCorrection = 0;
        prefix(F("ARMED")); Serial.println(F("inputs stable; automatic control active"));
      }
    }
  }
  if (uint32_t(now - lastLog) >= Config::LOG_MS) { lastLog = now; status(); }
  if (!armed || !newFrame) return;

  const uint16_t ph = get16(frame + 5) * 10;
  if (exchanging &&
      ((exchangeTank == Config::HIGH_TANK && ph >= target) ||
       (exchangeTank == Config::LOW_TANK && ph <= target))) {
    exchanging = false;
    mixing = true;
    stopped = now;
    setPumps(0);
    prefix(F("MIXING")); Serial.println(F("target reached; settling"));
  }
  if (mixing && now - stopped >= Config::MIX_MS) mixing = false;

  if (Config::PH_ONLY || levels.mode() == LevelMode::Unavailable) {
    levelCorrection = 0;
    startExchangeIfNeeded(ph);
    // Preserve master fallback: matched pump pairs without one-way level control.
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
    if (mask == 0) {
      const uint8_t otherTank = 1 - exchangeTank;
      mask = transferMask(otherTank, intoMain);
      if (mask != 0) {
        exchangeTank = otherTank;
        exchanging = false;
        mixing = true;
        stopped = now;
        prefix(F("ALTERNATE")); Serial.println(F("level recovery via other reservoir"));
      }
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
