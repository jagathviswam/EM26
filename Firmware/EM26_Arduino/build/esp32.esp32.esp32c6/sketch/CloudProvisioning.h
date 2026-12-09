#line 1 "C:\\Users\\jagath\\Documents\\Kaveon\\EM26\\EM26_Arduino\\CloudProvisioning.h"
/**
 * @file CloudProvisioning.h
 * @brief 360watts Cloud Device Claiming Client
 *
 * Checks GD25Q128 external flash for AWS IoT certificates. If not present:
 * Performs an HTTPS POST to https://api.360watts.com/api/devices/provision
 * with the Hardware ID and Claim Token to retrieve the Device ID, AWS IoT
 * endpoint, device certificate, and private key, saving them into flash.
 */

#pragma once

#include <Arduino.h>
#include "Config.h"
#include "ExternalFlashManager.h"

class CloudProvisioning {
public:
    CloudProvisioning();

    /**
     * @brief Initialize cloud credentials.
     * Loads existing certificates from external flash, or claims the device
     * via HTTPS if unprovisioned.
     * @return true if valid credentials are ready for MQTT connection.
     */
    bool begin();

    /**
     * @brief Force re-claim from cloud (can be triggered by Serial CLI 'claim').
     */
    bool forceClaim(const char *hwId, const char *claimToken);

    /**
     * @brief Apply hardcoded / pre-configured AWS IoT credentials directly to external flash.
     */
    bool applyHardcodedCredentials(const char *targetDeviceId = nullptr);

    /**
     * @brief Apply verified factory AWS IoT certificates directly to external flash.
     */
    bool applyFactoryCredentials();

    /**
     * @brief Force re-application of factory credentials (via CLI 'prov-factory').
     */
    bool forceFactoryCredentials();

    /** @brief Check and restore certificates/state from cloud backup vault. */
    bool restoreFromCloudBackup(const char *hwId);

    /** @brief Upload active certificates to cloud backup vault. */
    bool backupToCloudVault(const char *hwId);

    /** @brief Returns true if device has valid provisioned credentials. */
    bool isProvisioned() const;

    /** @brief Get the assigned Cloud Device ID (e.g. "0001360wem26"). */
    const char *getDeviceId() const;

    /** @brief Get the AWS IoT endpoint hostname. */
    const char *getMqttHost() const;

    /** @brief Get the device client certificate (PEM). */
    const char *getMqttCert() const;

    /** @brief Get the device private key (PEM). */
    const char *getMqttKey() const;

private:
    CloudRecord _record;
    bool        _isProvisioned;

    bool performClaimHttps(const char *hwId, const char *claimToken);
};

extern CloudProvisioning CloudProvisioner;
