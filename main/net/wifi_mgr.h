/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Wi-Fi configuration, setup AP management and station diagnostics.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "app_config.h"
#include "esp_err.h"
#include "settings/network_settings.h"

/** @brief Optional setup AP overrides, consumed during wifi_mgr_start_setup_ap(). */
typedef struct
{
    const char *ssid;         /**< NULL or empty generates a setup network name. */
    const char *password;     /**< NULL or empty generates a passphrase for this AP start. */
    const char *country_code; /**< Optional radio country code; NULL selects the default. */
    uint8_t channel;          /**< Zero uses the configured default channel. */
    uint8_t max_connection;   /**< Zero uses the default limit on simultaneous clients. */
    uint32_t address;         /**< Host-order AP address, with a fixed /24 mask. */
    bool management;          /**< Deliberate AP policy; station recovery need not pause for AP clients. */
} wifi_mgr_ap_config_t;

/** @brief One scan result copied by value; APs are matched by BSSID, not SSID. */
typedef struct
{
    char ssid[APP_WIFI_SSID_MAX_LEN];
    int8_t rssi; /**< Signal strength in dBm. */
    uint8_t authmode;
    uint8_t channel;
    uint8_t bssid[6];
    bool connected; /**< The station is currently associated with this BSSID. */
} wifi_mgr_scan_result_t;

/** @brief Station connection settings, consumed during wifi_mgr_init(). */
typedef struct
{
    const char *ssid;         /**< Empty or NULL disables the station. */
    const char *password;     /**< NULL or empty for an open network. */
    const char *country_code; /**< Optional radio country code. */
    const char *bssid;        /**< Optional access point lock; absent or invalid text leaves it unlocked. */
    int max_retries;          /**< Station retry budget; zero uses the default and negative is invalid. */
    ipv4_profile_t ipv4;
    bool csi_ofdm; /**< Prefer native OFDM training fields on startup or restore the pre-trial station rate policy. */
} wifi_mgr_config_t;

/** @brief Snapshot of the associated station AP, independent of DHCP. */
typedef struct
{
    char ssid[APP_WIFI_SSID_MAX_LEN];
    int8_t rssi; /**< Signal strength in dBm. */
    uint8_t authmode;
    uint8_t channel;
    uint8_t bssid[6];
} wifi_mgr_sta_ap_info_t;

/** @brief Recovery diagnostics retained separately from the active reconnect state.
 *
 * Uptime fields are milliseconds since boot; zero means not observed. The
 * persistence layer stores this layout directly, so keep its binary layout stable.
 */
typedef struct
{
    uint8_t last_disconnect_reason;      /**< Wi-Fi driver reason code, not an ESP error code. */
    int64_t last_disconnect_uptime_ms;   /**< Uptime of the most recent disconnect. */
    uint32_t disconnect_count;           /**< Observed disconnects since boot. */
    uint32_t reconnect_attempts;         /**< Recovery connect attempts for the current outage, reset after a successful lease. */
    uint32_t hard_recover_count;         /**< Hosted transport recoveries attempted since boot. */
    int32_t last_hard_recover_err;       /**< Result of the latest hard recovery, stored as an esp_err_t value. */
    int64_t last_hard_recover_uptime_ms; /**< Uptime of the recorded hard recovery. */
} wifi_mgr_diag_t;

/** @brief Configure and start the station. Successful startup does not imply an address. */
esp_err_t wifi_mgr_init(const wifi_mgr_config_t *cfg);
/** @brief Wait for the station to become address-ready during the bounded startup wait. */
esp_err_t wifi_mgr_wait_for_ip(uint32_t timeout_ms);
/** @brief Initialize the serialization lock before the HTTP and network tasks start. */
esp_err_t wifi_mgr_control_init(void);
/** @brief Try to serialize CSI commands with scans, reconfiguration and transport recovery. */
bool wifi_mgr_csi_lock(void);
/** @brief Release a successful wifi_mgr_csi_lock(). */
void wifi_mgr_csi_unlock(void);
/** @brief Prevent late radio initialization during a trial from initiating a coprocessor update. */
void wifi_mgr_finish_boot(void);
/** @return Tracked station connectivity, not whether the setup AP is running. */
bool wifi_mgr_is_connected(void);
bool wifi_mgr_sta_associated(void);
bool wifi_mgr_scan_available(void);
unsigned wifi_mgr_ap_clients(void);
/** @brief Request station recovery using the configured reconnect policy. */
esp_err_t wifi_mgr_force_reconnect(void);
/** @brief Recover the Hosted transport, or request station reconnect on native Wi-Fi. */
esp_err_t wifi_mgr_force_transport_recover(void);
/** @brief Start provisioning AP+STA mode; NULL uses defaults including a generated passphrase. */
esp_err_t wifi_mgr_start_setup_ap(const wifi_mgr_ap_config_t *cfg);
/** @brief Retire the AP without dropping a working station.
 * @param force Allow stopping during an address conflict, even with local clients.
 */
esp_err_t wifi_mgr_stop_setup_ap(bool force);
/** @brief Move an existing AP to a nonoverlapping subnet without restarting the station. */
esp_err_t wifi_mgr_readdress_ap(uint32_t address);
/** @return Whether provisioning AP mode is currently active. */
bool wifi_mgr_is_setup_ap_active(void);
/** @return Borrowed setup SSID text; empty when inactive and mutable on a later AP start. */
const char *wifi_mgr_get_setup_ap_ssid(void);
/** @return Generated passphrase for local display, or an empty string for custom credentials or an inactive AP. */
const char *wifi_mgr_get_setup_ap_password(void);
/** @brief Format the station IPv4 address into a caller buffer; allow 16 bytes including the NUL. */
esp_err_t wifi_mgr_get_sta_ip(char *out, size_t out_len);
/** @brief Read the station MAC from an initialized radio, without starting it or waiting for a busy Wi-Fi lock. */
esp_err_t wifi_mgr_get_sta_mac(uint8_t mac[6]);
/** @return True for a station gateway; writes network byte order only on success. */
bool wifi_mgr_get_sta_gateway(uint32_t *out_addr);
/** @brief Run any deferred C6 update after the host OTA image is marked valid.
 * Running it earlier could restart the host before validation and cause rollback.
 */
void wifi_mgr_run_deferred_c6_update(void);
/** @brief Copy the version actually reported by the running coprocessor, not the bundled image's version.
 * @return False before a successful query or on hardware without a coprocessor.
 */
bool wifi_mgr_get_c6_version(char *out, size_t out_len);
/** @brief Format the setup AP's IPv4 address separately from the station address. */
esp_err_t wifi_mgr_get_ap_ip(char *out, size_t out_len);
/** @brief Copy association metadata using the serialized Wi-Fi API; may wait for its mutex. */
esp_err_t wifi_mgr_get_sta_ap_info(wifi_mgr_sta_ap_info_t *out_info);
/** @brief Sample association and negotiated station PHY without waiting for a busy radio mutex. */
esp_err_t wifi_mgr_get_sta_link(wifi_mgr_sta_ap_info_t *out_info, char *phy, size_t size);
/** @brief Sample the setup AP's current channel and enabled protocols. Requires a background caller. */
void wifi_mgr_get_setup_link(uint8_t *channel, char *phy, size_t size);
/** @brief Try to read RSSI without waiting for the Wi-Fi API mutex.
 * @retval ESP_ERR_TIMEOUT The Wi-Fi API could not be acquired; leave the reading unchanged.
 */
esp_err_t wifi_mgr_try_get_sta_rssi(int8_t *out_rssi_dbm);
/** @brief Read station RSSI in dBm using the same bounded mutex wait as AP info. */
esp_err_t wifi_mgr_get_sta_rssi(int8_t *out_rssi_dbm);
/** @brief Run a bounded active scan and return distinct visible BSSIDs.
 * @param country_code Optional regulatory domain for this scan only. NULL or invalid input keeps the saved country.
 * @param[out] results Caller-owned array.
 * @param max_results Number of available entries in results.
 * @param[out] out_count Number of entries returned; initialized to zero before scanning.
 * @return ESP_OK for a completed scan; timeout or driver errors are propagated.
 */
esp_err_t wifi_mgr_scan(const char *country_code, wifi_mgr_scan_result_t *results, size_t max_results, size_t *out_count);
/** @brief Copy live recovery counters without querying the Wi-Fi driver or flash. */
void wifi_mgr_get_diag(wifi_mgr_diag_t *out);
/** @return Static, untranslated disconnect reason label for logs and diagnostics. */
const char *wifi_mgr_reason_to_str(uint8_t reason);
