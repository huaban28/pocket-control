#include "ha_provisioning_protocol.h"

#include <string.h>

#define HA_PROVISION_OP_START 0x01
#define HA_PROVISION_OP_DATA  0x02
#define HA_PROVISION_OP_END   0x03
#define HA_PROVISION_PACKET_MIN (1 + 12 + 16)

void ha_provision_rx_reset(ha_provision_rx_t *receiver)
{
    if (!receiver) return;
    memset(receiver, 0, sizeof(*receiver));
}

ha_provision_rx_result_t ha_provision_rx_accept(ha_provision_rx_t *receiver,
                                                const uint8_t *frame,
                                                size_t frame_length)
{
    if (!receiver || !frame || frame_length == 0) {
        return HA_PROVISION_RX_BAD_FRAME;
    }

    if (frame[0] == HA_PROVISION_OP_START) {
        if (frame_length != 3) return HA_PROVISION_RX_BAD_FRAME;
        size_t expected = (size_t)frame[1] | ((size_t)frame[2] << 8);
        ha_provision_rx_reset(receiver);
        if (expected < HA_PROVISION_PACKET_MIN ||
            expected > sizeof(receiver->packet)) {
            return HA_PROVISION_RX_BAD_LENGTH;
        }
        receiver->expected_length = expected;
        receiver->active = true;
        return HA_PROVISION_RX_MORE;
    }

    if (!receiver->active) return HA_PROVISION_RX_BAD_FRAME;
    if (frame[0] == HA_PROVISION_OP_DATA) {
        if (frame_length < 3) return HA_PROVISION_RX_BAD_FRAME;
        if (frame[1] != receiver->next_sequence) {
            return HA_PROVISION_RX_BAD_SEQUENCE;
        }
        size_t data_length = frame_length - 2;
        if (receiver->received_length + data_length >
            receiver->expected_length) {
            return HA_PROVISION_RX_BAD_LENGTH;
        }
        memcpy(receiver->packet + receiver->received_length,
               frame + 2, data_length);
        receiver->received_length += data_length;
        receiver->next_sequence++;
        return HA_PROVISION_RX_MORE;
    }
    if (frame[0] == HA_PROVISION_OP_END) {
        if (frame_length != 1 ||
            receiver->received_length != receiver->expected_length) {
            return HA_PROVISION_RX_BAD_LENGTH;
        }
        receiver->active = false;
        return HA_PROVISION_RX_COMPLETE;
    }
    return HA_PROVISION_RX_BAD_FRAME;
}
