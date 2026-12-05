#line 1 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\SystemWatchdog.cpp"
/**
 * @file SystemWatchdog.cpp
 * @brief Enterprise Memory Management, Heap Fragmentation Guard & Hardware Task WDT Implementation
 */

#include "SystemWatchdog.h"
#include "ExternalFlashManager.h"
#include "OfflineStorageManager.h"
#include "PowerCalculator.h"
#include "MqttManager.h"
#include "esp_task_wdt.h"

SystemWatchdog Watchdog;

SystemWatchdog::SystemWatchdog()
    : _lastCheckMs(0),
      _minFreeHeap(0xFFFFFFFF),
      _minMaxAlloc(0xFFFFFFFF),
      _wdtEnabled(false)
{
}

bool SystemWatchdog::begin() {
    Serial.println("\n[wdt] ===== Initializing Hardware Watchdog & Memory Monitor =====");

    _minFreeHeap = ESP.getFreeHeap();
    _minMaxAlloc = ESP.getMaxAllocHeap();

    Serial.printf("[wdt] Baseline Free Heap : %u bytes\n", _minFreeHeap);
    Serial.printf("[wdt] Baseline Max Block : %u bytes (mbedTLS requires >= 16KB)\n", _minMaxAlloc);
    Serial.printf("[wdt] WDT Timeout        : %d seconds\n", WDT_TIMEOUT_SECONDS);

    // Initialize ESP32 Task Watchdog Timer
    esp_task_wdt_config_t twdt_config = {
        .timeout_ms = WDT_TIMEOUT_SECONDS * 1000,
        .idle_core_mask = 0,
        .trigger_panic = true,
    };

    esp_err_t err = esp_task_wdt_init(&twdt_config);
    if (err == ESP_ERR_INVALID_STATE) {
        // If already initialized by framework, reconfigure it
        err = esp_task_wdt_reconfigure(&twdt_config);
    }

    if (err == ESP_OK) {
        esp_task_wdt_add(NULL); // Subscribe current Arduino task (loopTask)
        _wdtEnabled = true;
        Serial.println("[wdt] Hardware Task Watchdog ENABLED and subscribed to loopTask.");
    } else {
        Serial.printf("[wdt] WARNING: Failed to initialize Task Watchdog (err=0x%x)\n", err);
    }

    Serial.println("[wdt] ===== Watchdog & Memory Guard Ready =====\n");
    return _wdtEnabled;
}

void SystemWatchdog::feed() {
    if (_wdtEnabled) {
        esp_task_wdt_reset();
    }
}

void SystemWatchdog::update() {
    feed();

    uint32_t now = millis();
    if (now - _lastCheckMs < MEMORY_CHECK_INTERVAL_MS) {
        return;
    }
    _lastCheckMs = now;

    uint32_t currentFree = ESP.getFreeHeap();
    uint32_t currentMaxAlloc = ESP.getMaxAllocHeap();

    if (currentFree < _minFreeHeap) _minFreeHeap = currentFree;
    if (currentMaxAlloc < _minMaxAlloc) _minMaxAlloc = currentMaxAlloc;

    // 1. Critical Level: Heap exhaustion or severe fragmentation
    if (currentFree < HEAP_CRIT_THRESHOLD || currentMaxAlloc < HEAP_MAX_ALLOC_CRIT) {
        performEmergencyRestart("Low Memory / Heap Fragmentation", currentFree, currentMaxAlloc);
        return;
    }

    // 2. Warning Level: Memory is getting low
    if (currentFree < HEAP_WARN_THRESHOLD) {
        Serial.printf("[wdt] WARNING: Low memory detected! Free: %u B, MaxBlock: %u B (MinSeen: %u B)\n",
                      currentFree, currentMaxAlloc, _minFreeHeap);
    }
}

void SystemWatchdog::performEmergencyRestart(const char *reason, uint32_t freeH, uint32_t maxA) {
    Serial.println("\n!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!");
    Serial.printf(" [wdt] EMERGENCY SAFETY ACTION: %s\n", reason);
    Serial.printf(" [wdt] Free Heap: %u B (Limit: %u B) | Max Block: %u B (Limit: %u B)\n",
                  freeH, HEAP_CRIT_THRESHOLD, maxA, HEAP_MAX_ALLOC_CRIT);
    Serial.println(" [wdt] Saving cumulative kWh energy to external flash...");

    // Persist energy counters and offline metadata so zero data is lost
    MeterCalculator.saveEnergyImmediate();
    OfflineStorage.flushMeta();

    // If MQTT is connected, publish emergency diagnostic event
    if (MqttClient.isConnected()) {
        char eventBuf[128];
        snprintf(eventBuf, sizeof(eventBuf),
                 "{\"event\":\"maintenance_reboot\",\"free\":%u,\"max_block\":%u}",
                 freeH, maxA);
        MqttClient.publishEvent(eventBuf);
        delay(500); // Give TLS socket time to push packet out
    }

    Serial.println(" [wdt] Triggering clean maintenance reboot for memory defragmentation...");
    Serial.println("!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!\n");
    delay(200);
    ESP.restart();
}

void SystemWatchdog::printMemoryReport() {
    uint32_t currentFree = ESP.getFreeHeap();
    uint32_t currentMaxAlloc = ESP.getMaxAllocHeap();

    Serial.println("\n--- MEMORY & WATCHDOG DIAGNOSTIC REPORT ---");
    Serial.printf("Current Free Heap        : %u bytes\n", currentFree);
    Serial.printf("Lowest Free Heap Ever    : %u bytes\n", _minFreeHeap);
    Serial.printf("Largest Contiguous Block : %u bytes\n", currentMaxAlloc);
    Serial.printf("Lowest Max Block Ever    : %u bytes\n", _minMaxAlloc);
    Serial.printf("Task Watchdog Status     : %s (Timeout: %d s)\n",
                  _wdtEnabled ? "ACTIVE (Healthy)" : "DISABLED", WDT_TIMEOUT_SECONDS);
    Serial.println("-------------------------------------------\n");
}

uint32_t SystemWatchdog::getFreeHeap() const {
    return ESP.getFreeHeap();
}

uint32_t SystemWatchdog::getMaxAllocHeap() const {
    return ESP.getMaxAllocHeap();
}

uint32_t SystemWatchdog::getMinFreeHeap() const {
    return _minFreeHeap;
}
