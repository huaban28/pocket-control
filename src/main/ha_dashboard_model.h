#pragma once

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    HA_ENTITY_UNKNOWN = 0,
    HA_ENTITY_LIGHT,
    HA_ENTITY_SWITCH,
    HA_ENTITY_SENSOR,
    HA_ENTITY_BINARY_SENSOR,
    HA_ENTITY_CLIMATE,
    HA_ENTITY_OTHER,
} ha_entity_kind_t;

ha_entity_kind_t ha_entity_kind_from_id(const char *entity_id);
const char *ha_entity_display_name(const char *entity_id);
bool ha_entity_can_toggle(ha_entity_kind_t kind);
size_t ha_selection_move(size_t current, size_t count, int direction);
bool ha_build_state_url(const char *base_url, const char *entity_id,
                        char *output, size_t output_size);
bool ha_build_service_url(const char *base_url, ha_entity_kind_t kind,
                          char *output, size_t output_size);
