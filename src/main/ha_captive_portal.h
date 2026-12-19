#pragma once

#include <stdbool.h>

// Classification is intentionally independent from ESP-IDF so the network
// gate can be covered by host tests. The probe endpoint must return HTTP 204
// without redirects when unrestricted Internet access is available.
typedef enum {
    HA_CAPTIVE_PROBE_UNAVAILABLE = 0,
    HA_CAPTIVE_PROBE_OPEN,
    HA_CAPTIVE_PROBE_LOGIN_REQUIRED,
} ha_captive_probe_result_t;

typedef enum {
    HA_NETWORK_GATE_READY = 0,
    HA_NETWORK_GATE_PORTAL,
    HA_NETWORK_GATE_HA_UNAVAILABLE,
    HA_NETWORK_GATE_OFFLINE,
} ha_network_gate_result_t;

ha_captive_probe_result_t ha_captive_probe_classify(bool request_completed,
                                                    int status_code);
ha_network_gate_result_t ha_network_gate_decide(
    bool ha_endpoint_reached, ha_captive_probe_result_t captive_probe);
