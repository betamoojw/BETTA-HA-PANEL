/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief CSI capture and display activity on camera-free panels.
 */
#pragma once

#include "net/network_support.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#if APP_NETWORK_WIFI && CONFIG_APP_PANEL_VARIANT_S3_480 && CONFIG_IDF_TARGET_ESP32S3 && CONFIG_ESP_WIFI_CSI_ENABLED
/** @brief S3 native CSI driver. */
#  define APP_WIFI_CSI_NATIVE 1
#else
/** @brief S3 native CSI driver. */
#  define APP_WIFI_CSI_NATIVE 0
#endif

#if APP_NETWORK_HOSTED_WIFI && CONFIG_APP_PANEL_VARIANT_4INCH_720 && CONFIG_ESP_HOSTED_HOST_FEAT_PEER_DATA
/** @brief P4 paired radio transport. */
#  define APP_WIFI_CSI_HOSTED 1
#else
/** @brief P4 paired radio transport. */
#  define APP_WIFI_CSI_HOSTED 0
#endif

/** @brief Compile the worker only with an available transport. */
#define APP_WIFI_CSI (APP_WIFI_CSI_NATIVE || APP_WIFI_CSI_HOSTED)

struct runtime_settings;
typedef struct cJSON cJSON;

/** @return True for native CSI or a reachable CSI-capable C6 with a live lease. */
bool wifi_csi_available(void);
/** @brief Apply committed options without starting a radio or waiting on its lock. */
void wifi_csi_configure(const struct runtime_settings *settings);
/** @brief Invalidate old samples on every association change. NULL means disconnected. */
void wifi_csi_station_changed(const uint8_t *bssid);
/** @brief Copy one rate-limited training-field sample from the native or Hosted callback. */
void wifi_csi_receive(const uint8_t mac[6], const int8_t *iq, size_t length);
/** @brief Check that a pending probe still belongs to the current capture. */
bool wifi_csi_epoch_current(uint32_t epoch);
/** @brief Run capture control and signal processing on the existing network worker. */
void wifi_csi_tick(bool station_enabled);
#if APP_WIFI_CSI
/** @brief Apply pending CSI activity from the UI task, with touch and preview taking priority. */
void wifi_csi_display_tick(void (*dismiss_saver)(void));
#endif
/** @brief Append read-only telemetry to a public settings response. */
bool wifi_csi_add_status_json(cJSON *root);
