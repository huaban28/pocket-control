#include "ha_config_store.h"

#include "nvs.h"

#include <string.h>

#define HA_CONFIG_NAMESPACE      "ha_cfg"
#define HA_CONFIG_BLOB_KEY       "current"
#define HA_CONFIG_SETUP_KEY      "setup"
#define HA_CONFIG_RECORD_MAGIC   0x48414346u
#define HA_CONFIG_RECORD_VERSION 1u

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t config_size;
    uint32_t checksum;
    ha_config_t config;
} ha_config_record_t;

static void copy_text(char *destination, size_t destination_size,
                      const char *source)
{
    if (!destination || destination_size == 0) return;
    if (!source) source = "";
    size_t length = strnlen(source, destination_size - 1);
    memcpy(destination, source, length);
    destination[length] = '\0';
}

esp_err_t ha_config_store_load(ha_config_t *config)
{
    if (!config) return ESP_ERR_INVALID_ARG;

    nvs_handle_t handle;
    esp_err_t error = nvs_open(HA_CONFIG_NAMESPACE, NVS_READONLY, &handle);
    if (error != ESP_OK) return error;

    ha_config_record_t record = { 0 };
    size_t record_size = sizeof(record);
    error = nvs_get_blob(handle, HA_CONFIG_BLOB_KEY, &record, &record_size);
    nvs_close(handle);
    if (error != ESP_OK) return error;
    if (record_size != sizeof(record) ||
        record.magic != HA_CONFIG_RECORD_MAGIC ||
        record.version != HA_CONFIG_RECORD_VERSION ||
        record.config_size != sizeof(record.config) ||
        record.checksum != ha_config_checksum(&record.config) ||
        ha_config_validate(&record.config) != HA_CONFIG_OK) {
        memset(&record, 0, sizeof(record));
        return ESP_ERR_INVALID_CRC;
    }

    memcpy(config, &record.config, sizeof(*config));
    memset(&record, 0, sizeof(record));
    return ESP_OK;
}

esp_err_t ha_config_store_save(const ha_config_t *config)
{
    if (!config || ha_config_validate(config) != HA_CONFIG_OK) {
        return ESP_ERR_INVALID_ARG;
    }

    ha_config_record_t record = {
        .magic = HA_CONFIG_RECORD_MAGIC,
        .version = HA_CONFIG_RECORD_VERSION,
        .config_size = sizeof(record.config),
        .checksum = ha_config_checksum(config),
        .config = *config,
    };
    nvs_handle_t handle;
    esp_err_t error = nvs_open(HA_CONFIG_NAMESPACE, NVS_READWRITE, &handle);
    if (error != ESP_OK) {
        memset(&record, 0, sizeof(record));
        return error;
    }
    error = nvs_set_blob(handle, HA_CONFIG_BLOB_KEY, &record, sizeof(record));
    if (error == ESP_OK) error = nvs_set_u8(handle, HA_CONFIG_SETUP_KEY, 0);
    if (error == ESP_OK) error = nvs_commit(handle);
    nvs_close(handle);
    memset(&record, 0, sizeof(record));
    return error;
}

esp_err_t ha_config_store_setup_requested(bool *requested)
{
    if (!requested) return ESP_ERR_INVALID_ARG;
    *requested = false;

    nvs_handle_t handle;
    esp_err_t error = nvs_open(HA_CONFIG_NAMESPACE, NVS_READONLY, &handle);
    if (error == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (error != ESP_OK) return error;

    uint8_t value = 0;
    error = nvs_get_u8(handle, HA_CONFIG_SETUP_KEY, &value);
    nvs_close(handle);
    if (error == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (error == ESP_OK) *requested = value != 0;
    return error;
}

esp_err_t ha_config_store_set_setup_requested(bool requested)
{
    nvs_handle_t handle;
    esp_err_t error = nvs_open(HA_CONFIG_NAMESPACE, NVS_READWRITE, &handle);
    if (error != ESP_OK) return error;
    error = nvs_set_u8(handle, HA_CONFIG_SETUP_KEY, requested ? 1 : 0);
    if (error == ESP_OK) error = nvs_commit(handle);
    nvs_close(handle);
    return error;
}

void ha_config_load_build_defaults(ha_config_t *config)
{
    if (!config) return;
    memset(config, 0, sizeof(*config));
    copy_text(config->wifi_ssid, sizeof(config->wifi_ssid), CONFIG_HA_WIFI_SSID);
    copy_text(config->wifi_password, sizeof(config->wifi_password),
              CONFIG_HA_WIFI_PASSWORD);
    copy_text(config->base_url, sizeof(config->base_url), CONFIG_HA_BASE_URL);
    copy_text(config->access_token, sizeof(config->access_token),
              CONFIG_HA_ACCESS_TOKEN);
    copy_text(config->entity_ids[0], sizeof(config->entity_ids[0]),
              CONFIG_HA_ENTITY_1);
    copy_text(config->entity_ids[1], sizeof(config->entity_ids[1]),
              CONFIG_HA_ENTITY_2);
    copy_text(config->entity_ids[2], sizeof(config->entity_ids[2]),
              CONFIG_HA_ENTITY_3);
    copy_text(config->entity_ids[3], sizeof(config->entity_ids[3]),
              CONFIG_HA_ENTITY_4);
}
