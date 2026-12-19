#include "fap_screenshot_protocol.h"

#include <string.h>

void fap_screenshot_parser_reset(fap_screenshot_parser_t *parser)
{
    if (parser) parser->matched = 0;
}

bool fap_screenshot_parser_feed(fap_screenshot_parser_t *parser, uint8_t byte)
{
    if (!parser) return false;

    static const char command[] = FAP_SCREENSHOT_COMMAND;
    const size_t command_length = sizeof(command) - 1;
    if (byte == (uint8_t)command[parser->matched]) {
        parser->matched++;
        if (parser->matched == command_length) {
            parser->matched = 0;
            return true;
        }
        return false;
    }

    // The command contains no second 'F', so a mismatching 'F' can safely be
    // treated as the beginning of the next candidate without a full KMP table.
    parser->matched = byte == (uint8_t)command[0] ? 1 : 0;
    return false;
}
