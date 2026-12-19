#include "ha_config.h"

#include "ha_dashboard_model.h"

#include <string.h>

static bool has_prefix(const char *value, const char *prefix)
{
    return value && prefix && strncmp(value, prefix, strlen(prefix)) == 0;
}

static size_t bounded_length(const char *value, size_t limit)
{
    size_t length = 0;
    if (!value) return limit;
    while (length < limit && value[length] != '\0') length++;
    return length;
}

static bool contains_control(const char *value)
{
    if (!value) return true;
    for (const unsigned char *cursor = (const unsigned char *)value;
         *cursor; cursor++) {
        if (*cursor < 0x20 || *cursor == 0x7f) return true;
    }
    return false;
}

static bool token_is_valid(const char *token)
{
    if (!token || token[0] == '\0') return false;
    for (const unsigned char *cursor = (const unsigned char *)token;
         *cursor; cursor++) {
        if (*cursor <= 0x20 || *cursor == 0x7f) return false;
    }
    return true;
}

ha_config_result_t ha_config_validate(const ha_config_t *config)
{
    if (!config || config->wifi_ssid[0] == '\0') {
        return HA_CONFIG_WIFI_REQUIRED;
    }
    if (bounded_length(config->wifi_ssid, sizeof(config->wifi_ssid)) >=
        sizeof(config->wifi_ssid)) {
        return HA_CONFIG_WIFI_TOO_LONG;
    }
    if (bounded_length(config->wifi_password, sizeof(config->wifi_password)) >=
        sizeof(config->wifi_password)) {
        return HA_CONFIG_PASSWORD_TOO_LONG;
    }
    if (config->base_url[0] == '\0') return HA_CONFIG_URL_REQUIRED;
    if (bounded_length(config->base_url, sizeof(config->base_url)) >=
            sizeof(config->base_url) ||
        (!has_prefix(config->base_url, "https://") &&
         !has_prefix(config->base_url, "http://")) ||
        contains_control(config->base_url)) {
        return HA_CONFIG_URL_INVALID;
    }
    if (config->access_token[0] == '\0') return HA_CONFIG_TOKEN_REQUIRED;
    if (bounded_length(config->access_token, sizeof(config->access_token)) >=
            sizeof(config->access_token) ||
        !token_is_valid(config->access_token)) {
        return HA_CONFIG_TOKEN_INVALID;
    }

    size_t entity_count = 0;
    for (size_t i = 0; i < HA_CONFIG_MAX_ENTITIES; i++) {
        const char *entity_id = config->entity_ids[i];
        if (entity_id[0] == '\0') continue;
        entity_count++;
        if (bounded_length(entity_id, HA_CONFIG_ENTITY_ID_SIZE) >=
                HA_CONFIG_ENTITY_ID_SIZE ||
            ha_entity_kind_from_id(entity_id) == HA_ENTITY_UNKNOWN ||
            contains_control(entity_id)) {
            return HA_CONFIG_ENTITY_INVALID;
        }
    }
    return entity_count > 0 ? HA_CONFIG_OK : HA_CONFIG_ENTITY_REQUIRED;
}

const char *ha_config_result_name(ha_config_result_t result)
{
    switch (result) {
    case HA_CONFIG_OK: return "ok";
    case HA_CONFIG_WIFI_REQUIRED: return "wifi_required";
    case HA_CONFIG_WIFI_TOO_LONG: return "wifi_too_long";
    case HA_CONFIG_PASSWORD_TOO_LONG: return "password_too_long";
    case HA_CONFIG_URL_REQUIRED: return "url_required";
    case HA_CONFIG_URL_INVALID: return "url_invalid";
    case HA_CONFIG_TOKEN_REQUIRED: return "token_required";
    case HA_CONFIG_TOKEN_INVALID: return "token_invalid";
    case HA_CONFIG_ENTITY_REQUIRED: return "entity_required";
    case HA_CONFIG_ENTITY_INVALID: return "entity_invalid";
    default: return "invalid";
    }
}

uint32_t ha_config_checksum(const ha_config_t *config)
{
    if (!config) return 0;
    const uint8_t *bytes = (const uint8_t *)config;
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < sizeof(*config); i++) {
        hash ^= bytes[i];
        hash *= 16777619u;
    }
    return hash;
}
