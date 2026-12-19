#include "ha_captive_portal.h"

ha_captive_probe_result_t ha_captive_probe_classify(bool request_completed,
                                                    int status_code)
{
    if (!request_completed) return HA_CAPTIVE_PROBE_UNAVAILABLE;
    if (status_code == 204) return HA_CAPTIVE_PROBE_OPEN;

    // Captive portals commonly replace the expected 204 response with a login
    // page (2xx), a redirect (3xx), or HTTP 511 Network Authentication Required.
    if ((status_code >= 200 && status_code < 400) || status_code == 511) {
        return HA_CAPTIVE_PROBE_LOGIN_REQUIRED;
    }
    return HA_CAPTIVE_PROBE_UNAVAILABLE;
}

ha_network_gate_result_t ha_network_gate_decide(
    bool ha_endpoint_reached, ha_captive_probe_result_t captive_probe)
{
    if (ha_endpoint_reached) return HA_NETWORK_GATE_READY;
    if (captive_probe == HA_CAPTIVE_PROBE_LOGIN_REQUIRED) {
        return HA_NETWORK_GATE_PORTAL;
    }
    if (captive_probe == HA_CAPTIVE_PROBE_OPEN) {
        return HA_NETWORK_GATE_HA_UNAVAILABLE;
    }
    return HA_NETWORK_GATE_OFFLINE;
}
