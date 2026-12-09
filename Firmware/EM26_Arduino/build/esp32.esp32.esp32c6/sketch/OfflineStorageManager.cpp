#line 1 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\OfflineStorageManager.cpp"
/**
 * @file OfflineStorageManager.cpp
 * @brief 15MB External Flash Offline Telemetry Buffer Engine Implementation
 */

#include "OfflineStorageManager.h"
#include "SystemWatchdog.h"

OfflineStorageManager OfflineStorage;

OfflineStorageManager::OfflineStorageManager()
    : _unwrittenRecords(0),
      _lastMetaSaveMs(0)
{
    memset(&_meta, 0, sizeof(_meta));
}

bool OfflineStorageManager::begin() {
    if (!loadMeta()) {
        Serial.println("[offline] Initializing fresh offline storage metadata (ping-pong A/B)...");
        _meta.magic = 0xAA55E266;
        _meta.seq = 0;
        _meta.writeIndex = 0;
        _meta.readIndex = 0;
        _meta.count = 0;
        _meta.lastTimestamp = 0;
        saveMeta();
    } else {
        Serial.printf("[offline] Offline storage ready. Pending records: %lu (seq=%lu)\n",
                      _meta.count, _meta.seq);
    }
    return true;
}

uint32_t OfflineStorageManager::getRecordAddress(uint32_t slotIndex) const {
    uint32_t sectorIndex = slotIndex / OFFLINE_RECORDS_PER_SEC;
    uint32_t offsetInSector = (slotIndex % OFFLINE_RECORDS_PER_SEC) * OFFLINE_RECORD_SIZE;
    return ADDR_OFFLINE_START + (sectorIndex * FLASH_SECTOR_SIZE) + offsetInSector;
}

uint16_t OfflineStorageManager::calcRecordChecksum(const OfflineRecord &rec) const {
    const uint8_t *p = (const uint8_t *)&rec;
    size_t len = sizeof(OfflineRecord) - sizeof(rec.checksum);
    uint16_t sum = 0;
    for (size_t i = 0; i < len; i++) {
        sum += p[i];
    }
    return sum;
}

uint16_t OfflineStorageManager::calcMetaChecksum(const OfflineMetaRecord &m) const {
    const uint8_t *p = (const uint8_t *)&m;
    size_t len = sizeof(OfflineMetaRecord) - sizeof(m.checksum);
    uint16_t sum = 0;
    for (size_t i = 0; i < len; i++) {
        sum += p[i];
    }
    return sum;
}

bool OfflineStorageManager::saveMeta() {
    _meta.magic = 0xAA55E266;
    _meta.seq++;
    _meta.checksum = calcMetaChecksum(_meta);
    uint32_t targetSector = (_meta.seq & 1) ? ADDR_OFFLINE_META_SECTOR_B : ADDR_OFFLINE_META_SECTOR;
    FlashStorage.eraseSector(targetSector);
    bool ok = FlashStorage.writeData(targetSector, (const uint8_t *)&_meta, sizeof(_meta));
    if (ok) {
        _unwrittenRecords = 0;
        _lastMetaSaveMs = millis();
    }
    return ok;
}

bool OfflineStorageManager::flushMeta() {
    if (_unwrittenRecords > 0) {
        return saveMeta();
    }
    return true;
}

bool OfflineStorageManager::loadMeta() {
    OfflineMetaRecord candA, candB;
    FlashStorage.readData(ADDR_OFFLINE_META_SECTOR, (uint8_t *)&candA, sizeof(candA));
    FlashStorage.readData(ADDR_OFFLINE_META_SECTOR_B, (uint8_t *)&candB, sizeof(candB));

    bool validA = (candA.magic == 0xAA55E266 &&
                   candA.checksum == calcMetaChecksum(candA) &&
                   candA.writeIndex < OFFLINE_MAX_RECORDS &&
                   candA.readIndex < OFFLINE_MAX_RECORDS &&
                   candA.count <= OFFLINE_MAX_RECORDS);

    bool validB = (candB.magic == 0xAA55E266 &&
                   candB.checksum == calcMetaChecksum(candB) &&
                   candB.writeIndex < OFFLINE_MAX_RECORDS &&
                   candB.readIndex < OFFLINE_MAX_RECORDS &&
                   candB.count <= OFFLINE_MAX_RECORDS);

    if (validA && validB) {
        _meta = (candB.seq > candA.seq) ? candB : candA;
        return true;
    } else if (validA) {
        _meta = candA;
        return true;
    } else if (validB) {
        _meta = candB;
        return true;
    }
    return false;
}

bool OfflineStorageManager::isRecordValid(const OfflineRecord &rec) const {
    return (rec.magic == 0xE260 && rec.checksum == calcRecordChecksum(rec));
}

bool OfflineStorageManager::storeRecord(const ThreePhaseMeterData &data, uint32_t timestamp) {
    Watchdog.feed();

    // FIFO rotation: If buffer is 95% full, delete oldest 1 day of records
    bool rotated = false;
    if (_meta.count >= OFFLINE_95_PCT_RECORDS) {
        Serial.println("[offline] Storage at 95% capacity. Rotating oldest 1 day of records...");
        _meta.readIndex = (_meta.readIndex + OFFLINE_1DAY_RECORDS) % OFFLINE_MAX_RECORDS;
        _meta.count -= OFFLINE_1DAY_RECORDS;
        rotated = true;
    }

    uint32_t slot = _meta.writeIndex % OFFLINE_MAX_RECORDS;

    // Erase sector when writing to the very first record of that sector
    if ((slot % OFFLINE_RECORDS_PER_SEC) == 0) {
        uint32_t sectorAddr = ADDR_OFFLINE_START + ((slot / OFFLINE_RECORDS_PER_SEC) * FLASH_SECTOR_SIZE);
        FlashStorage.eraseSector(sectorAddr);
    }

    static OfflineRecord rec;
    memset(&rec, 0, sizeof(rec));
    rec.timestamp = timestamp;
    rec.vA = data.phaseA.voltage;
    rec.vB = data.phaseB.voltage;
    rec.vC = data.phaseC.voltage;
    rec.iA = data.phaseA.current;
    rec.iB = data.phaseB.current;
    rec.iC = data.phaseC.current;
    rec.magic = 0xE260;
    rec.checksum = calcRecordChecksum(rec);

    uint32_t writeAddr = getRecordAddress(slot);
    bool ok = FlashStorage.writeData(writeAddr, (const uint8_t *)&rec, sizeof(rec));

    if (ok) {
        _meta.writeIndex = (_meta.writeIndex + 1) % OFFLINE_MAX_RECORDS;
        if (_meta.count < OFFLINE_MAX_RECORDS) {
            _meta.count++;
        }
        _meta.lastTimestamp = timestamp;
        _unwrittenRecords++;

        // Batch metadata writes (every 12 records or 60s) to prevent flash wear & power-loss corruption
        if (rotated || _unwrittenRecords >= 12 || (millis() - _lastMetaSaveMs >= 60000UL)) {
            saveMeta();
        }
    }
    return ok;
}

bool OfflineStorageManager::hasRecords() const {
    return _meta.count > 0;
}

uint32_t OfflineStorageManager::getPendingCount() const {
    return _meta.count;
}

uint32_t OfflineStorageManager::getLastTimestamp() const {
    return _meta.lastTimestamp;
}

uint8_t OfflineStorageManager::readChunk(OfflineRecord *outRecords, uint8_t maxCount) {
    if (!outRecords || _meta.count == 0 || maxCount == 0) return 0;

    uint8_t toRead = (_meta.count < maxCount) ? (uint8_t)_meta.count : maxCount;
    for (uint8_t i = 0; i < toRead; i++) {
        uint32_t slot = (_meta.readIndex + i) % OFFLINE_MAX_RECORDS;
        uint32_t addr = getRecordAddress(slot);
        FlashStorage.readData(addr, (uint8_t *)&outRecords[i], sizeof(OfflineRecord));
    }
    return toRead;
}

void OfflineStorageManager::confirmSent(uint8_t count) {
    if (count == 0) return;
    if (count > _meta.count) count = _meta.count;

    _meta.readIndex = (_meta.readIndex + count) % OFFLINE_MAX_RECORDS;
    _meta.count -= count;
    saveMeta();
}

void OfflineStorageManager::clearStorage() {
    Serial.println("[offline] All data synced. Resetting offline buffer pointers...");
    _meta.writeIndex = 0;
    _meta.readIndex = 0;
    _meta.count = 0;
    saveMeta();
    Serial.println("[offline] Storage pointers reset complete (zero latency).");
}
