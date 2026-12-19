#include "ha_config.h"

#include <assert.h>
#include <string.h>

static ha_config_t valid_config(void)
{
    ha_config_t config = { 0 };
    strcpy(config.wifi_ssid, "Home Wi-Fi");
    strcpy(config.wifi_password, "not-a-real-password");
    strcpy(config.base_url, "https://home.example.test");
    strcpy(config.access_token, "not-a-real-token");
    strcpy(config.entity_ids[0], "sensor.room_temperature");
    return config;
}

int main(void)
{
    ha_config_t config = valid_config();
    assert(ha_config_validate(&config) == HA_CONFIG_OK);
    assert(strcmp(ha_config_result_name(HA_CONFIG_OK), "ok") == 0);
    uint32_t checksum = ha_config_checksum(&config);
    assert(checksum != 0);
    config.wifi_ssid[0] = 'h';
    assert(ha_config_checksum(&config) != checksum);

    config = valid_config();
    config.wifi_ssid[0] = '\0';
    assert(ha_config_validate(&config) == HA_CONFIG_WIFI_REQUIRED);
    config = valid_config();
    strcpy(config.base_url, "home.example.test");
    assert(ha_config_validate(&config) == HA_CONFIG_URL_INVALID);
    config = valid_config();
    strcpy(config.access_token, "token with spaces");
    assert(ha_config_validate(&config) == HA_CONFIG_TOKEN_INVALID);
    config = valid_config();
    config.entity_ids[0][0] = '\0';
    assert(ha_config_validate(&config) == HA_CONFIG_ENTITY_REQUIRED);
    config = valid_config();
    strcpy(config.entity_ids[0], "invalid");
    assert(ha_config_validate(&config) == HA_CONFIG_ENTITY_INVALID);
    return 0;
}
