#pragma once

#include "bsp_button.h"
#include "ha_config.h"

bool home_assistant_pin_private(void);
void home_assistant_app_start(const ha_config_t *config);
void home_assistant_app_stop(void);
// Returns true when the user requests a reboot into browser provisioning.
bool home_assistant_app_key(bsp_btn_t btn, bsp_btn_ev_t event);
