#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FAP_SCREENSHOT_COMMAND "FAP_SCREENSHOT_V1\n"

typedef struct {
    size_t matched;
} fap_screenshot_parser_t;

void fap_screenshot_parser_reset(fap_screenshot_parser_t *parser);
bool fap_screenshot_parser_feed(fap_screenshot_parser_t *parser, uint8_t byte);
