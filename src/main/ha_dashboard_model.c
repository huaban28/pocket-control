#include "ha_dashboard_model.h"

#include <stdio.h>
#include <string.h>

static bool has_domain(const char *entity_id, const char *domain)
{
    if (!entity_id || !domain) return false;
    size_t domain_len = strlen(domain);
    return strncmp(entity_id, domain, domain_len) == 0 &&
           entity_id[domain_len] == '.' && entity_id[domain_len + 1] != '\0';
}

ha_entity_kind_t ha_entity_kind_from_id(const char *entity_id)
{
    if (has_domain(entity_id, "light")) return HA_ENTITY_LIGHT;
    if (has_domain(entity_id, "switch")) return HA_ENTITY_SWITCH;
    if (has_domain(entity_id, "sensor")) return HA_ENTITY_SENSOR;
    if (has_domain(entity_id, "binary_sensor")) return HA_ENTITY_BINARY_SENSOR;
    if (has_domain(entity_id, "climate")) return HA_ENTITY_CLIMATE;
    if (entity_id && entity_id[0] != '.') {
        const char *separator = strchr(entity_id, '.');
        if (separator && separator[1] != '\0') return HA_ENTITY_OTHER;
    }
    return HA_ENTITY_UNKNOWN;
}

static bool has_suffix(const char *value, const char *suffix)
{
    if (!value || !suffix) return false;
    size_t value_len = strlen(value);
    size_t suffix_len = strlen(suffix);
    return value_len >= suffix_len &&
           strcmp(value + value_len - suffix_len, suffix) == 0;
}

// These concise labels are intentionally semantic rather than device-specific:
// common Home Assistant sensor suffixes remain readable on the 240 px display.
const char *ha_entity_display_name(const char *entity_id)
{
    if (!has_domain(entity_id, "sensor")) return NULL;
    if (has_suffix(entity_id, "_relative_humidity")) return "湿度";
    if (has_suffix(entity_id, "_co2_density")) return "二氧化碳";
    if (has_suffix(entity_id, "_pm25_density")) return "PM2.5";
    if (has_suffix(entity_id, "_temperature")) return "温度";
    return NULL;
}

bool ha_entity_can_toggle(ha_entity_kind_t kind)
{
    return kind == HA_ENTITY_LIGHT || kind == HA_ENTITY_SWITCH;
}

size_t ha_selection_move(size_t current, size_t count, int direction)
{
    if (count == 0) return 0;
    current %= count;
    if (direction < 0) return current == 0 ? count - 1 : current - 1;
    if (direction > 0) return (current + 1) % count;
    return current;
}

static bool build_url(const char *base_url, const char *suffix,
                      char *output, size_t output_size)
{
    if (!base_url || !suffix || !output || output_size == 0 ||
        base_url[0] == '\0' || suffix[0] == '\0') {
        return false;
    }

    size_t base_len = strlen(base_url);
    while (base_len > 0 && base_url[base_len - 1] == '/') base_len--;
    if (base_len == 0) return false;

    int written = snprintf(output, output_size, "%.*s%s",
                           (int)base_len, base_url, suffix);
    return written > 0 && (size_t)written < output_size;
}

bool ha_build_state_url(const char *base_url, const char *entity_id,
                        char *output, size_t output_size)
{
    if (!entity_id || ha_entity_kind_from_id(entity_id) == HA_ENTITY_UNKNOWN) {
        return false;
    }

    char suffix[96];
    int written = snprintf(suffix, sizeof(suffix), "/api/states/%s", entity_id);
    if (written <= 0 || (size_t)written >= sizeof(suffix)) return false;
    return build_url(base_url, suffix, output, output_size);
}

bool ha_build_service_url(const char *base_url, ha_entity_kind_t kind,
                          char *output, size_t output_size)
{
    const char *domain = NULL;
    if (kind == HA_ENTITY_LIGHT) domain = "light";
    if (kind == HA_ENTITY_SWITCH) domain = "switch";
    if (!domain) return false;

    char suffix[64];
    int written = snprintf(suffix, sizeof(suffix),
                           "/api/services/%s/toggle", domain);
    if (written <= 0 || (size_t)written >= sizeof(suffix)) return false;
    return build_url(base_url, suffix, output, output_size);
}
