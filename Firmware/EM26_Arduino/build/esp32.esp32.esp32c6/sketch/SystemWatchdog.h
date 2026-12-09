#line 1 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\SystemWatchdog.h"
/**
 * @file SystemWatchdog.h
 * @brief Enterprise Memory Management, Heap Fragmentation Guard & Hardware Task WDT
 *
 * Prevents memory exhaustion and crashes during 24/7 continuous operation.
 * - Monitors total free heap and largest contiguous allocatable block (critical for mbedTLS).
 * - Triggers graceful persistence and clean restart if memory becomes critically fragmented.
 * - Manages the hardware Task Watchdog Timer (30s) to recover from infinite loops or network freezes.
 */

#pragma once

#include <Arduino.h>
#include "Config.h"

class SystemWatchdog {
public:
    SystemWatchdog();

    /**
     * @brief Initialize Hardware Task WDT and memory tracking baselines.
     */
    bool begin();

    /**
     * @brief Feed the hardware watchdog timer.
     */
    void feed();

    /**
     * @brief Periodic health check. Call in loop().
     * Checks heap fragmentation and feeds the watchdog.
     */
    void update();

    /**
     * @brief Print memory diagnostics to Serial.
     */
    void printMemoryReport();

    /**
     * @brief Get current free heap in bytes.
     */
    uint32_t getFreeHeap() const;

    /**
     * @brief Get largest allocatable contiguous block in bytes.
     */
    uint32_t getMaxAllocHeap() const;

    /**
     * @brief Get lowest free heap recorded since boot.
     */
    uint32_t getMinFreeHeap() const;

private:
    uint32_t _lastCheckMs;
    uint32_t _minFreeHeap;
    uint32_t _minMaxAlloc;
    bool     _wdtEnabled;

    void performEmergencyRestart(const char *reason, uint32_t freeH, uint32_t maxA);
};

extern SystemWatchdog Watchdog;
