#include "ha_provisioning_protocol.h"

#include <assert.h>
#include <string.h>

int main(void)
{
    ha_provision_rx_t receiver;
    ha_provision_rx_reset(&receiver);

    const uint8_t start[] = { 0x01, 29, 0 };
    assert(ha_provision_rx_accept(&receiver, start, sizeof(start)) ==
           HA_PROVISION_RX_MORE);
    uint8_t first[20] = { 0x02, 0 };
    memset(first + 2, 0xaa, sizeof(first) - 2);
    assert(ha_provision_rx_accept(&receiver, first, sizeof(first)) ==
           HA_PROVISION_RX_MORE);
    uint8_t second[13] = { 0x02, 1 };
    memset(second + 2, 0xbb, sizeof(second) - 2);
    assert(ha_provision_rx_accept(&receiver, second, sizeof(second)) ==
           HA_PROVISION_RX_MORE);
    const uint8_t end[] = { 0x03 };
    assert(ha_provision_rx_accept(&receiver, end, sizeof(end)) ==
           HA_PROVISION_RX_COMPLETE);
    assert(receiver.received_length == 29);
    assert(receiver.packet[0] == 0xaa);
    assert(receiver.packet[28] == 0xbb);

    assert(ha_provision_rx_accept(&receiver, start, sizeof(start)) ==
           HA_PROVISION_RX_MORE);
    uint8_t wrong_sequence[] = { 0x02, 1, 0 };
    assert(ha_provision_rx_accept(&receiver, wrong_sequence,
                                  sizeof(wrong_sequence)) ==
           HA_PROVISION_RX_BAD_SEQUENCE);
    const uint8_t too_short[] = { 0x01, 10, 0 };
    assert(ha_provision_rx_accept(&receiver, too_short, sizeof(too_short)) ==
           HA_PROVISION_RX_BAD_LENGTH);
    return 0;
}
