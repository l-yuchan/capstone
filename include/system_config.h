#pragma once
#include <stdint.h>

namespace Config {
constexpr uint8_t ADDRESS = 0x12;
constexpr uint8_t HIGH_TANK = 0, LOW_TANK = 1, MAIN_TANK = 2;
// Distances from each sensor face to water, NOT water depth.
constexpr uint16_t MIN_MM[3] = {40, 40, 20};
constexpr uint16_t MAX_MM[3] = {100, 100, 70};
constexpr uint16_t MAIN_TARGET_MM = 45;
constexpr uint16_t LEVEL_BAND_MM = 20;
constexpr uint16_t PH_TARGET = 700;  // pH * 100
constexpr uint16_t PH_BAND = 20;
constexpr uint32_t STALE_MS = 2500;
// Rest after a completed pH exchange, not between pump pulses.
constexpr uint32_t MIX_MS = 30000;
constexpr uint32_t SESSION_PUMP_MS = 60000;
// Change only after measuring actual 5 V rail and two buffer voltages.
constexpr float ADC_VREF = 5.0f;
constexpr float PH_SLOPE = 3.5f;
constexpr float PH_OFFSET = 0.0f;
}
