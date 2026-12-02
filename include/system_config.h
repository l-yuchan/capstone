#pragma once
#include <stdint.h>

#ifndef CAPSTONE_PH_ONLY
#define CAPSTONE_PH_ONLY 0
#endif

namespace Config {
constexpr bool PH_ONLY = CAPSTONE_PH_ONLY != 0;
constexpr uint8_t ADDRESS = 0x12;
constexpr uint8_t HIGH_TANK = 0, LOW_TANK = 1, MAIN_TANK = 2;
// Distances from each sensor face to water, NOT water depth.
constexpr uint16_t MIN_MM[3] = {40, 40, 20};
constexpr uint16_t MAX_MM[3] = {100, 100, 70};
constexpr uint16_t MAIN_TARGET_MM = 45;
constexpr uint16_t LEVEL_BAND_MM = 20;
// pH * 1000; sensor telemetry stays pH * 100 (resolution 0.01).
constexpr uint16_t PH_BAND = 10;
constexpr uint32_t ARM_CHECK_MS = 1000;
constexpr uint32_t HEALTHY_MS = 10000;
constexpr uint32_t RETRY_MS = 30000;
constexpr uint32_t LOG_MS = 10000;
constexpr uint32_t HOURLY_PUMP_MS = 600000;
constexpr uint32_t STALE_MS = 2500;
// Rest after a completed pH exchange, not between pump pulses.
constexpr uint32_t MIX_MS = 30000;
constexpr uint32_t BURST_PUMP_MS = 60000;
// Change only after measuring actual 5 V rail and two buffer voltages.
constexpr float ADC_VREF = 5.0f;
constexpr float PH_SLOPE = 3.5f;
constexpr float PH_OFFSET = 1.4f;
}
