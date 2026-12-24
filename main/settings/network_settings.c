/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 */
#include "settings/network_settings.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "settings/runtime_settings.h"

static const char *const s_names[] = {"address", "netmask", "gateway", "dns1", "dns2"};
static const char *const s_fields[][5] = {
    {"wifi.ipv4.address", "wifi.ipv4.netmask", "wifi.ipv4.gateway", "wifi.ipv4.dns1", "wifi.ipv4.dns2"},
    {"ethernet.ipv4.address", "ethernet.ipv4.netmask", "ethernet.ipv4.gateway", "ethernet.ipv4.dns1", "ethernet.ipv4.dns2"},
};

static bool parse_ip(const char *text, uint32_t *out)
{
    uint32_t address = 0;
    for (unsigned i = 0; i < 4; ++i)
    {
        if (*text < '0' || *text > '9' || (*text == '0' && text[1] >= '0' && text[1] <= '9'))
        {
            return false;
        }
        unsigned octet = 0;
        do
        {
            octet = octet * 10 + (unsigned) (*text++ - '0');
            if (octet > 255)
            {
                return false;
            }
        } while (*text >= '0' && *text <= '9');
        if (*text++ != (i == 3 ? '\0' : '.'))
        {
            return false;
        }
        address = address << 8 | octet;
    }
    *out = address;
    return true;
}

void network_ipv4_format(uint32_t address, char out[16])
{
    out[0] = '\0';
    if (address)
    {
        snprintf(out, 16, "%u.%u.%u.%u", (unsigned) (address >> 24), (unsigned) (address >> 16 & 255), (unsigned) (address >> 8 & 255),
                 (unsigned) (address & 255));
    }
}

static bool unicast(uint32_t address)
{
    unsigned first = address >> 24;
    return first != 0 && first != 127 && first < 224;
}

static bool usable_mask(uint32_t mask)
{
    uint32_t hosts = ~mask;
    return mask && hosts >= 3 && (hosts & (hosts + 1)) == 0;
}

bool network_ipv4_host_valid(uint32_t address, uint32_t mask)
{
    uint32_t host = address & ~mask;
    return usable_mask(mask) && unicast(address) && host && host != ~mask;
}

static bool overlaps(uint32_t address, uint32_t mask, uint32_t ap)
{
    uint32_t common = mask & NETWORK_AP_NETMASK;
    return address && mask && ((address ^ ap) & common) == 0;
}

uint32_t network_ap_address(uint32_t sta_address, uint32_t sta_mask, uint32_t eth_address, uint32_t eth_mask)
{
    static const uint32_t choices[] = {0xc0a80401, 0xac1fff01, 0x0affff01}; /* 192.168.4.1, 172.31.255.1, 10.255.255.1 */
    for (size_t i = 0; i < sizeof(choices) / sizeof(*choices); ++i)
    {
        if (!overlaps(sta_address, sta_mask, choices[i]) && !overlaps(eth_address, eth_mask, choices[i]))
        {
            return choices[i];
        }
    }
    return 0;
}

bool network_password_valid(const char *password, bool station)
{
    size_t n = strlen(password);
    if (!n)
    {
        return true;
    }
    if (n < 8 || n > (station ? 64 : 63))
    {
        return false;
    }
    for (size_t i = 0; i < n; ++i)
    {
        unsigned char c = (unsigned char) password[i];
        if (c < 0x20 || c > 0x7e || (n == 64 && !isxdigit(c)))
        {
            return false;
        }
    }
    return true;
}

bool network_settings_json_text(const char *text, size_t size)
{
    if (memchr(text, '\0', size))
    {
        return false;
    }
    for (size_t i = 0; i + 1 < size; ++i)
    {
        if (text[i] == '\\' && size - i >= 6 && !memcmp(text + i, "\\u0000", 6))
        {
            return false;
        }
        if (text[i] == '\\')
        {
            ++i;
        }
    }
    return true;
}

static network_field_error_t read_profile(const cJSON *obj, ipv4_profile_t *profile, bool eth, bool from_storage)
{
    if (!obj)
    {
        return (network_field_error_t) {0};
    }
    if (!cJSON_IsObject(obj))
    {
        return (network_field_error_t) {eth ? "ethernet.ipv4" : "wifi.ipv4", "invalid_type"};
    }
    uint32_t *values[] = {&profile->address, &profile->netmask, &profile->gateway, &profile->dns1, &profile->dns2};
    const cJSON *item;
    cJSON_ArrayForEach(item, obj)
    {
        if (cJSON_GetObjectItemCaseSensitive(obj, item->string) != item)
        {
            return (network_field_error_t) {eth ? "ethernet.ipv4" : "wifi.ipv4", "duplicate_field"};
        }
        if (!strcmp(item->string, "enabled"))
        {
            if (!cJSON_IsBool(item))
            {
                return (network_field_error_t) {eth ? "ethernet.ipv4.enabled" : "wifi.ipv4.enabled", "invalid_type"};
            }
            profile->enabled = cJSON_IsTrue(item);
        }
        else if (!strcmp(item->string, "mode"))
        {
            const char *mode = cJSON_GetStringValue(item);
            if (!mode || (strcmp(mode, "dhcp") && strcmp(mode, "static")))
            {
                return (network_field_error_t) {eth ? "ethernet.ipv4.mode" : "wifi.ipv4.mode", "invalid_mode"};
            }
            profile->static_ip = !strcmp(mode, "static");
        }
        else
        {
            size_t i = 0;
            while (i < sizeof(values) / sizeof(*values) && strcmp(item->string, s_names[i]))
            {
                ++i;
            }
            if (i == sizeof(values) / sizeof(*values))
            {
                return (network_field_error_t) {eth ? "ethernet.ipv4" : "wifi.ipv4", "unknown_field"};
            }
            const char *text = cJSON_GetStringValue(item);
            uint32_t address = 0;
            if (!text || (*text && (!parse_ip(text, &address) || !(i == 1 ? usable_mask(address) : unicast(address)))))
            {
                return (network_field_error_t) {s_fields[eth][i], i == 1 ? "invalid_netmask" : "invalid_ipv4"};
            }
            *values[i] = address;
        }
    }
    /* Older releases allowed these values. Keep saved profiles readable, but reject them on edits. */
    if (!from_storage && profile->enabled && profile->static_ip && network_ipv4_host_valid(profile->address, profile->netmask))
    {
        for (size_t i = 3; i < sizeof(values) / sizeof(*values); ++i)
        {
            uint32_t dns = *values[i];
            if (dns && !((dns ^ profile->address) & profile->netmask) && !network_ipv4_host_valid(dns, profile->netmask))
            {
                return (network_field_error_t) {s_fields[eth][i], "invalid_host"};
            }
        }
    }
    return (network_field_error_t) {0};
}

static network_field_error_t read_ap(const cJSON *obj, runtime_settings_t *settings, bool from_storage, bool *ap_secret)
{
    if (!obj)
    {
        return (network_field_error_t) {0};
    }
    if (!cJSON_IsObject(obj))
    {
        return (network_field_error_t) {"wifi.ap", "invalid_type"};
    }
    const cJSON *item;
    cJSON_ArrayForEach(item, obj)
    {
        if (cJSON_GetObjectItemCaseSensitive(obj, item->string) != item)
        {
            return (network_field_error_t) {"wifi.ap", "duplicate_field"};
        }
        if (!strcmp(item->string, "policy"))
        {
            const char *policy = cJSON_GetStringValue(item);
            if (!policy || (strcmp(policy, "auto") && strcmp(policy, "always")))
            {
                return (network_field_error_t) {"wifi.ap.policy", "invalid_mode"};
            }
            settings->wifi_ap_always = !strcmp(policy, "always");
        }
        else if (from_storage && !strcmp(item->string, "password_set") && cJSON_IsBool(item))
        {
            *ap_secret = cJSON_IsTrue(item);
        }
        else if (!from_storage && !strcmp(item->string, "password"))
        {
            const char *password = cJSON_GetStringValue(item);
            if (!password || !*password || !network_password_valid(password, false) || cJSON_HasObjectItem(obj, "clear_password"))
            {
                return (network_field_error_t) {"wifi.ap.password", "invalid_password"};
            }
            strcpy(settings->wifi_ap_password, password);
        }
        else if (!from_storage && !strcmp(item->string, "clear_password") && cJSON_IsTrue(item))
        {
            settings->wifi_ap_password[0] = '\0';
        }
        else
        {
            return (network_field_error_t) {"wifi.ap", "unknown_field"};
        }
    }
    return (network_field_error_t) {0};
}

static network_field_error_t read_mdns_hostname(const cJSON *root, runtime_settings_t *settings)
{
    const char *field = "mdns_hostname";
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(root, field);
    if (!item)
    {
        return (network_field_error_t) {0};
    }
    for (const cJSON *other = item->next; other; other = other->next)
    {
        if (!strcmp(other->string, field))
        {
            return (network_field_error_t) {field, "duplicate_field"};
        }
    }
    const char *name = cJSON_GetStringValue(item);
    if (!name)
    {
        return (network_field_error_t) {field, "invalid_type"};
    }
    const size_t length = strlen(name);
    if (length >= sizeof(settings->mdns_hostname) || (length && (name[0] == '-' || name[length - 1] == '-')) ||
        strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-") != length)
    {
        return (network_field_error_t) {field, "invalid_hostname"};
    }
    for (size_t i = 0; i < length; ++i)
    {
        settings->mdns_hostname[i] = (char) tolower((unsigned char) name[i]);
    }
    settings->mdns_hostname[length] = '\0';
    return (network_field_error_t) {0};
}

network_field_error_t network_settings_read(const cJSON *root, runtime_settings_t *settings, bool from_storage, bool *ap_secret)
{
    const cJSON *wifi = cJSON_GetObjectItemCaseSensitive(root, "wifi");
    const cJSON *eth = cJSON_GetObjectItemCaseSensitive(root, "ethernet");
    if (eth && !cJSON_IsObject(eth))
    {
        return (network_field_error_t) {"ethernet", "invalid_type"};
    }
    if (eth && (cJSON_GetArraySize(eth) != 1 || !cJSON_HasObjectItem(eth, "ipv4")))
    {
        return (network_field_error_t) {"ethernet.ipv4", "unknown_field"};
    }
    network_field_error_t error = read_profile(cJSON_GetObjectItemCaseSensitive(wifi, "ipv4"), &settings->wifi_ipv4, false, from_storage);
    if (!error.code)
    {
        error = read_profile(cJSON_GetObjectItemCaseSensitive(eth, "ipv4"), &settings->ethernet_ipv4, true, from_storage);
    }
    if (!error.code)
    {
        error = read_ap(cJSON_GetObjectItemCaseSensitive(wifi, "ap"), settings, from_storage, ap_secret);
    }
    return error.code ? error : read_mdns_hostname(root, settings);
}

static bool write_profile(cJSON *parent, const ipv4_profile_t *profile)
{
    cJSON *obj = cJSON_AddObjectToObject(parent, "ipv4");
    if (!obj || !cJSON_AddBoolToObject(obj, "enabled", profile->enabled) ||
        !cJSON_AddStringToObject(obj, "mode", profile->static_ip ? "static" : "dhcp"))
    {
        return false;
    }
    const uint32_t values[] = {profile->address, profile->netmask, profile->gateway, profile->dns1, profile->dns2};
    for (size_t i = 0; i < sizeof(values) / sizeof(*values); ++i)
    {
        char text[16];
        network_ipv4_format(values[i], text);
        if (!cJSON_AddStringToObject(obj, s_names[i], text))
        {
            return false;
        }
    }
    return true;
}

bool network_settings_write(cJSON *root, cJSON *wifi, const runtime_settings_t *settings, bool sta, bool eth, bool ap)
{
    if (sta && !write_profile(wifi, &settings->wifi_ipv4))
    {
        return false;
    }
    if (eth)
    {
        cJSON *ethernet = cJSON_AddObjectToObject(root, "ethernet");
        if (!ethernet || !write_profile(ethernet, &settings->ethernet_ipv4))
        {
            return false;
        }
    }
    if (ap)
    {
        cJSON *obj = cJSON_AddObjectToObject(wifi, "ap");
        if (!obj || !cJSON_AddStringToObject(obj, "policy", settings->wifi_ap_always ? "always" : "auto") ||
            !cJSON_AddBoolToObject(obj, "password_set", settings->wifi_ap_password[0] != '\0'))
        {
            return false;
        }
    }
    return cJSON_AddStringToObject(root, "mdns_hostname", settings->mdns_hostname) != NULL;
}

static network_field_error_t validate_static(const ipv4_profile_t *profile, bool eth)
{
    if (!usable_mask(profile->netmask))
    {
        return (network_field_error_t) {s_fields[eth][1], "invalid_netmask"};
    }
    if (!network_ipv4_host_valid(profile->address, profile->netmask))
    {
        return (network_field_error_t) {s_fields[eth][0], "invalid_host"};
    }
    if (profile->gateway && (!network_ipv4_host_valid(profile->gateway, profile->netmask) || profile->gateway == profile->address ||
                             ((profile->gateway ^ profile->address) & profile->netmask)))
    {
        return (network_field_error_t) {s_fields[eth][2], "invalid_gateway"};
    }
    return (network_field_error_t) {0};
}

network_field_error_t network_settings_validate(const runtime_settings_t *settings, bool sta, bool eth, bool ap)
{
    const ipv4_profile_t empty = {0};
    const ipv4_profile_t *wifi = sta && settings->wifi_ipv4.enabled && settings->wifi_ipv4.static_ip ? &settings->wifi_ipv4 : &empty;
    const ipv4_profile_t *wired =
        eth && settings->ethernet_ipv4.enabled && settings->ethernet_ipv4.static_ip ? &settings->ethernet_ipv4 : &empty;
    network_field_error_t error = wifi != &empty ? validate_static(wifi, false) : (network_field_error_t) {0};
    if (!error.code && wired != &empty)
    {
        error = validate_static(wired, true);
    }
    if (!error.code && wifi->address && wifi->address == wired->address)
    {
        return (network_field_error_t) {"ethernet.ipv4.address", "duplicate_address"};
    }
    if (!error.code && ap && !network_ap_address(wifi->address, wifi->netmask, wired->address, wired->netmask))
    {
        return (network_field_error_t) {"wifi.ap.policy", "ap_subnet_conflict"};
    }
    return error;
}

static bool profile_changes(const ipv4_profile_t *a, const ipv4_profile_t *b)
{
    return a->enabled != b->enabled ||
           (a->enabled &&
            (a->static_ip != b->static_ip || (a->static_ip && (a->address != b->address || a->netmask != b->netmask ||
                                                               a->gateway != b->gateway || a->dns1 != b->dns1 || a->dns2 != b->dns2))));
}

unsigned network_settings_changes(const runtime_settings_t *before, const runtime_settings_t *after)
{
    unsigned changes = 0;
    if (profile_changes(&before->wifi_ipv4, &after->wifi_ipv4) || strcmp(before->wifi_country_code, after->wifi_country_code) ||
        (after->wifi_ipv4.enabled && (strcmp(before->wifi_ssid, after->wifi_ssid) || strcmp(before->wifi_password, after->wifi_password) ||
                                      strcmp(before->wifi_bssid, after->wifi_bssid))))
    {
        changes |= NETWORK_CHANGE_STA;
    }
    if (profile_changes(&before->ethernet_ipv4, &after->ethernet_ipv4))
    {
        changes |= NETWORK_CHANGE_ETH;
    }
    if (before->wifi_ap_always != after->wifi_ap_always || strcmp(before->wifi_ap_password, after->wifi_ap_password))
    {
        changes |= NETWORK_CHANGE_AP;
    }
    return changes;
}
