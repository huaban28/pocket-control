#include "ha_captive_portal.h"

#include <assert.h>

int main(void)
{
    assert(ha_captive_probe_classify(false, 0) ==
           HA_CAPTIVE_PROBE_UNAVAILABLE);
    assert(ha_captive_probe_classify(true, 204) == HA_CAPTIVE_PROBE_OPEN);
    assert(ha_captive_probe_classify(true, 200) ==
           HA_CAPTIVE_PROBE_LOGIN_REQUIRED);
    assert(ha_captive_probe_classify(true, 302) ==
           HA_CAPTIVE_PROBE_LOGIN_REQUIRED);
    assert(ha_captive_probe_classify(true, 511) ==
           HA_CAPTIVE_PROBE_LOGIN_REQUIRED);
    assert(ha_captive_probe_classify(true, 500) ==
           HA_CAPTIVE_PROBE_UNAVAILABLE);

    assert(ha_network_gate_decide(true, HA_CAPTIVE_PROBE_UNAVAILABLE) ==
           HA_NETWORK_GATE_READY);
    assert(ha_network_gate_decide(false, HA_CAPTIVE_PROBE_LOGIN_REQUIRED) ==
           HA_NETWORK_GATE_PORTAL);
    assert(ha_network_gate_decide(false, HA_CAPTIVE_PROBE_OPEN) ==
           HA_NETWORK_GATE_HA_UNAVAILABLE);
    assert(ha_network_gate_decide(false, HA_CAPTIVE_PROBE_UNAVAILABLE) ==
           HA_NETWORK_GATE_OFFLINE);
    return 0;
}
