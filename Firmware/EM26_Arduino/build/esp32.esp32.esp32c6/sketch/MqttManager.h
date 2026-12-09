#line 1 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\MqttManager.h"
/**
 * @file MqttManager.h
 * @brief Enterprise AWS IoT Core MQTT Client over Port 443 with ALPN
 *
 * Implements mutual TLS (mTLS) with client certificate and private key
 * loaded from GD25Q128 external flash.
 *
 * ALPN: "x-amzn-mqtt-ca" on Port 443 (firewall-proof).
 *
 * Subscribed Topics:
 *   - devices/<deviceId>/cmd
 *   - devices/<deviceId>/data/config
 *   - devices/<deviceId>/data/ota
 *   - devices/<deviceId>/data/wifi
 *   - devices/<deviceId>/data/time
 *
 * Published Topics:
 *   - devices/<deviceId>/data/energymeter (every 10s)
 *   - devices/<deviceId>/data/status      (heartbeat every 60s + LWT "offline")
 *   - devices/<deviceId>/ack              (command responses)
 */

#pragma once

#include <Arduino.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include "Config.h"
#include "CloudProvisioning.h"

class MqttManager {
public:
    MqttManager();

    /**
     * @brief Initialize AWS IoT client with credentials from CloudProvisioning.
     * @return true if initialized successfully.
     */
    bool begin();

    /**
     * @brief Called in loop() to maintain MQTT connection and dispatch incoming messages.
     */
    void update();

    /**
     * @brief Publish live 3-Phase electrical telemetry to /data/energymeter.
     * Uses d.timestamp if valid, or current time(nullptr).
     */
    bool publishTelemetry(const ThreePhaseMeterData &data);

    /**
     * @brief Publish 3-Phase electrical telemetry with an explicit exact timestamp (seconds).
     */
    bool publishTelemetryWithTs(const ThreePhaseMeterData &data, uint32_t timestamp);

    /**
     * @brief Buffer a 2-second telemetry sample in dynamic RAM for 1-minute batch upload.
     * Automatically flushes oldest sample to external flash if RAM buffer is full.
     */
    void queueTelemetrySample(const ThreePhaseMeterData &data);

    /**
     * @brief Move any unsent RAM-buffered samples into external flash (zero data loss on disconnect).
     */
    void divertRamBatchToOffline();

    /** @brief Flush ready 1-minute RAM batch records to AWS IoT in paced chunks. */
    bool flushRamBatch();

    /** @brief Get total samples currently buffered in dynamic RAM. */
    uint16_t getRamBufferedCount() const;

    /**
     * @brief Publish device heartbeat status to /data/status.
     */
    bool publishStatus(const char *statusStr = "online");

    /**
     * @brief Publish acknowledgment to /ack topic.
     */
    /**
     * @brief Publish acknowledgment to /ack topic.
     */
    bool publishAck(int configFlag, int otaFlag, int wifiFlag);

    /**
     * @brief Publish event JSON to /data/event topic.
     */
    bool publishEvent(const char *event, const char *type = "info", const char *message = "");

    /**
     * @brief Flush offline records in chunks of 5 when connected.
     * Wipes the 15MB offline area once all records have been transmitted.
     */
    bool syncOfflineData();

    /** @brief Check if MQTT is currently connected to AWS IoT Core. */
    bool isConnected();

    /** @brief Get the configured Device ID string. */
    const char *getDeviceId() const;

    /** @brief Get the online telemetry publish interval in ms. */
    uint32_t getTelemetryIntervalMs() const;

    /** @brief Get the offline storage interval in ms. */
    uint32_t getOfflineIntervalMs() const;

    /** @brief Set the telemetry publish interval in ms. */
    void setTelemetryIntervalMs(uint32_t intervalMs);

    /** @brief Set the offline storage interval in ms. */
    void setOfflineIntervalMs(uint32_t intervalMs);

private:
    WiFiClientSecure _secureClient;
    PubSubClient     _mqttClient;

    char _deviceId[33];
    char _mqttHost[128];

    // Topic Buffers
    char _topicCmd[64];
    char _topicConfig[64];
    char _topicOta[64];
    char _topicWifi[64];
    char _topicCalibration[64];
    char _topicTime[64];
    char _topicEnergy[64];
    char _topicStatus[64];
    char _topicAck[64];
    char _topicEvent[64];

    uint32_t _telemetryIntervalMs;
    uint32_t _offlineIntervalMs;

    uint32_t _lastTelemetryTimeMs;
    uint32_t _lastStatusTimeMs;
    uint32_t _lastReconnectAttemptMs;
    bool     _isConfigured;

    // Dynamic RAM 1-Minute Telemetry Batch Ring Buffer
    ThreePhaseMeterData *_ramBatch;
    uint16_t _ramHead;
    uint16_t _ramTail;
    uint16_t _ramCount;
    uint16_t _ramReadyToFlush;
    uint16_t _ramWindowCount;
    uint32_t _ramBatchStartMs;

    void constructTopics();
    bool connectBroker();
    void subscribeTopics();
    void handleIncomingMessage(char *topic, uint8_t *payload, unsigned int length);

    static void onMqttCallback(char *topic, uint8_t *payload, unsigned int length);
};

extern MqttManager MqttClient;
