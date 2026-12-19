#include "fap_screenshot_protocol.h"

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

static size_t count_commands(const char *stream)
{
    fap_screenshot_parser_t parser;
    fap_screenshot_parser_reset(&parser);
    size_t count = 0;
    for (const uint8_t *cursor = (const uint8_t *)stream; *cursor; cursor++) {
        if (fap_screenshot_parser_feed(&parser, *cursor)) count++;
    }
    return count;
}

int main(void)
{
    assert(count_commands(FAP_SCREENSHOT_COMMAND) == 1);
    assert(count_commands("noise\nFAP_SCREENSHOT_V1\nmore") == 1);
    assert(count_commands("FAP_SCREENFAP_SCREENSHOT_V1\n") == 1);
    assert(count_commands("FAP_SCREENSHOT_V1\r\n") == 0);
    assert(count_commands("FAP_SCREENSHOT_V1\nFAP_SCREENSHOT_V1\n") == 2);

    fap_screenshot_parser_t parser;
    fap_screenshot_parser_reset(&parser);
    assert(!fap_screenshot_parser_feed(&parser, 'F'));
    fap_screenshot_parser_reset(&parser);
    assert(parser.matched == 0);
    return 0;
}
