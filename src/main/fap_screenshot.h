#pragma once

#include "esp_err.h"

// Starts the observational USB screenshot service. The worker recognizes only
// FAP_SCREENSHOT_V1 and never resets the device or changes persisted settings.
esp_err_t fap_screenshot_start(void);
