#pragma once
#define WDTO_1S 0
#define __attribute__(x)
static int MCUSR;
inline void wdt_disable() {}
inline void wdt_enable(int) {}
inline void wdt_reset() {}
