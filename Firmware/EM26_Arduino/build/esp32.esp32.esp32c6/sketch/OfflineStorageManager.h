#line 1 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\OfflineStorageManager.h"
/**
 * @file OfflineStorageManager.h
 * @brief 15MB External Flash Offline Telemetry Buffer Engine
 *
 * Utilizes Sectors 256-4095 (15MB) of the GD25Q128 SPI NOR flash to store
 * 30-second periodic 3-phase records when offline (up to ~64 days of data).
 * Rotates FIFO when 95% full (deleting 1 day of data). Flushes in chunks of 5
 * when online, then wipes the 15MB storage cleanly.
 */

#pragma once

#include <Arduino.h>
#include "Config.h"
#include "ExternalFlashManager.h"

// Compact 32-byte binary record (TS, V, I only)
struct __attribute__((packed)) OfflineRecord {
    uint32_t timestamp;           // 4 bytes: Unix epoch timestamp
    float    vA, vB, vC;          // 12 bytes: Voltages (V)
    float    iA, iB, iC;          // 12 bytes: Currents (A)
    uint16_t magic;               // 2 bytes: 0xE260
    uint16_t checksum;            // 2 bytes: additive checksum
};
static_assert(sizeof(OfflineRecord) == OFFLINE_RECORD_SIZE, "OfflineRecord size must match OFFLINE_RECORD_SIZE");

// Metadata stored in Sector 5 (0x005000) & Sector 7 (0x007000) ping-pong
struct __attribute__((packed)) OfflineMetaRecord {
    uint32_t magic;               // 0xAA55E266
    uint32_t seq;                 // Monotonic sequence number for ping-pong wear leveling
    uint32_t writeIndex;          // Next write slot (0 .. OFFLINE_MAX_RECORDS - 1)
    uint32_t readIndex;           // Next read slot (0 .. OFFLINE_MAX_RECORDS - 1)
    uint32_t count;               // Total pending unsent records
    uint32_t lastTimestamp;       // Timestamp of last stored record
    uint16_t checksum;
};

class OfflineStorageManager {
public:
    OfflineStorageManager();

    bool begin();
    bool storeRecord(const ThreePhaseMeterData &data, uint32_t timestamp);
    bool flushMeta();
    bool isRecordValid(const OfflineRecord &rec) const;
    bool hasRecords() const;
    uint32_t getPendingCount() const;
    uint32_t getLastTimestamp() const;

    // Reads up to maxCount records starting at current readIndex
    uint8_t readChunk(OfflineRecord *outRecords, uint8_t maxCount);

    // Advances read pointer and updates metadata in flash
    void confirmSent(uint8_t count);

    // Wipes the 15MB offline area and resets metadata
    void clearStorage();

private:
    OfflineMetaRecord _meta;
    uint16_t _unwrittenRecords;
    uint32_t _lastMetaSaveMs;

    bool saveMeta();
    bool loadMeta();
    uint32_t getRecordAddress(uint32_t slotIndex) const;
    uint16_t calcRecordChecksum(const OfflineRecord &rec) const;
    uint16_t calcMetaChecksum(const OfflineMetaRecord &m) const;
    void ensureSectorErased(uint32_t slotIndex);
};

extern OfflineStorageManager OfflineStorage;
