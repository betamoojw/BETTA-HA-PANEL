/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 */
/** @file
 * @brief Saved IPv4 client profiles, AP policy and mDNS name, independent of interface state.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct cJSON cJSON;

#define NETWORK_AP_PASSWORD_CAPACITY 64
#define NETWORK_MDNS_HOSTNAME_CAPACITY 64
#define NETWORK_AP_NETMASK           UINT32_C(0xffffff00)

/** @brief IPv4 values are in host byte order; zero means not configured. */
typedef struct
{
    uint32_t address, netmask, gateway, dns1, dns2;
    bool enabled;
    bool static_ip;
} ipv4_profile_t;

typedef enum
{
    NETWORK_CHANGE_STA = 1,
    NETWORK_CHANGE_ETH = 2,
    NETWORK_CHANGE_AP = 4,
} network_change_t;

typedef struct
{
    const char *field;
    const char *code;
} network_field_error_t;

struct runtime_settings;

/** @brief Merge explicitly supplied network fields. A zeroed error indicates success. */
network_field_error_t network_settings_read(const cJSON *root, struct runtime_settings *settings, bool from_storage, bool *ap_secret);
/** @brief Write public profiles, optionally advertising the presence of a stored AP secret. */
bool network_settings_write(cJSON *root, cJSON *wifi, const struct runtime_settings *settings, bool sta, bool eth, bool ap);
/** @brief Validate the full candidate after merging fields and normalizing station credentials. */
network_field_error_t network_settings_validate(const struct runtime_settings *settings, bool sta, bool eth, bool ap);
/** @brief Return interfaces whose effective configuration changes (not dormant values). */
unsigned network_settings_changes(const struct runtime_settings *before, const struct runtime_settings *after);

/** @brief WPA2 passphrase for AP; STA also accepts a raw 64-digit hexadecimal key. */
bool network_password_valid(const char *password, bool station);
/** @brief cJSON strings are NUL-terminated; reject input with embedded literal or escaped NULs. */
bool network_settings_json_text(const char *text, size_t size);
/** @brief Whether the supplied address can serve as an IPv4 LAN host. */
bool network_ipv4_host_valid(uint32_t address, uint32_t mask);
/** @brief Format a host-order address; unset addresses become empty strings (16-byte buffer). */
void network_ipv4_format(uint32_t address, char out[16]);
/** @brief Choose a nonoverlapping AP /24, or return zero if none are available. */
uint32_t network_ap_address(uint32_t sta_address, uint32_t sta_mask, uint32_t eth_address, uint32_t eth_mask);
