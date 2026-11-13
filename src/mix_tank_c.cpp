#include <Arduino.h>

// Same wiring as pump_b: high->main, main->high, low->main, main->low.
constexpr uint8_t PUMP_PINS[] = {4, 5, 6, 7};
constexpr uint8_t PUMP_COUNT = sizeof(PUMP_PINS) / sizeof(PUMP_PINS[0]);
constexpr uint8_t ALL_PUMPS = (1 << PUMP_COUNT) - 1;
// Active-low relay modules energize on LOW and turn off on HIGH.
constexpr uint8_t PUMP_ON = LOW, PUMP_OFF = HIGH;
uint8_t activeMask = 0;

void setPumps(uint8_t mask) {
  for (uint8_t i = 0; i < PUMP_COUNT; ++i) {
    digitalWrite(PUMP_PINS[i], (mask & (1 << i)) ? PUMP_ON : PUMP_OFF);
  }
  activeMask = mask;
  Serial.print(F("PUMPS"));
  for (uint8_t i = 0; i < PUMP_COUNT; ++i) {
    Serial.print(' ');
    Serial.print(i + 1);
    Serial.print('=');
    Serial.print((mask & (1 << i)) ? F("ON") : F("OFF"));
  }
  Serial.println();
}

void setup() {
  // Preload HIGH before enabling outputs to keep active-low relays off.
  // External pull-ups are needed to hold them off before setup/during reset.
  for (uint8_t pin : PUMP_PINS) {
    digitalWrite(pin, PUMP_OFF);
    pinMode(pin, OUTPUT);
  }
  Serial.begin(115200);
  Serial.println(F("mix_tank_c: standalone manual pump control."));
  Serial.println(F("1-4=toggle pump, o=all ON, x=all OFF"));
  Serial.println(F("No sensor interlocks or automatic stop timer."));
  setPumps(0);
}

void loop() {
  if (!Serial.available()) return;
  const char command = Serial.read();
  if (command >= '1' && command <= '4') {
    setPumps(activeMask ^ (1 << (command - '1')));
  } else if (command == 'o') {
    setPumps(ALL_PUMPS);
  } else if (command == 'x') {
    setPumps(0);
  } else if (command != '\r' && command != '\n' && command != ' ' &&
             command != '\t') {
    Serial.println(F("Unknown command. 1-4=toggle, o=all ON, x=all OFF"));
  }
}
