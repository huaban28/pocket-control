#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define HA_CONFIG_MAX_ENTITIES       4
#define HA_CONFIG_WIFI_SSID_SIZE     33
#define HA_CONFIG_WIFI_PASSWORD_SIZE 65
#define HA_CONFIG_BASE_URL_SIZE      192
#define HA_CONFIG_ACCESS_TOKEN_SIZE  384
#define HA_CONFIG_ENTITY_ID_SIZE     64

typedef enum {
    HA_CONFIG_OK = 0,
    HA_CONFIG_WIFI_REQUIRED,
    HA_CONFIG_WIFI_TOO_LONG,
    HA_CONFIG_PASSWORD_TOO_LONG,
    HA_CONFIG_URL_REQUIRED,
    HA_CONFIG_URL_INVALID,
    HA_CONFIG_TOKEN_REQUIRED,
    HA_CONFIG_TOKEN_INVALID,
    HA_CONFIG_ENTITY_REQUIRED,
    HA_CONFIG_ENTITY_INVALID,
} ha_config_result_t;

typedef struct {
    char wifi_ssid[HA_CONFIG_WIFI_SSID_SIZE];
    char wifi_password[HA_CONFIG_WIFI_PASSWORD_SIZE];
    char base_url[HA_CONFIG_BASE_URL_SIZE];
    char access_token[HA_CONFIG_ACCESS_TOKEN_SIZE];
    char entity_ids[HA_CONFIG_MAX_ENTITIES][HA_CONFIG_ENTITY_ID_SIZE];
} ha_config_t;

ha_config_result_t ha_config_validate(const ha_config_t *config);
const char *ha_config_result_name(ha_config_result_t result);
uint32_t ha_config_checksum(const ha_config_t *config);
