#pragma once

#include "bsp_button.h"

#include <stdbool.h>

void ha_provisioning_app_start(void);
void ha_provisioning_app_stop(void);
// Returns true when an expired/failed session should restart with a new code.
bool ha_provisioning_app_key(bsp_btn_t btn, bsp_btn_ev_t event);
