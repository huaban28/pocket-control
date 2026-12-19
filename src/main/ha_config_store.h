#pragma once

#include "ha_config.h"

#include "esp_err.h"

// Stored credentials are never logged. The single versioned blob is committed
// atomically by NVS so a power loss cannot leave a partially updated config.
esp_err_t ha_config_store_load(ha_config_t *config);
esp_err_t ha_config_store_save(const ha_config_t *config);
esp_err_t ha_config_store_setup_requested(bool *requested);
esp_err_t ha_config_store_set_setup_requested(bool requested);

// Compile-time menuconfig values remain a migration fallback for devices that
// were flashed before browser provisioning existed.
void ha_config_load_build_defaults(ha_config_t *config);
