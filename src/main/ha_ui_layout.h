#pragma once

#include <stdbool.h>
#include <stddef.h>

#define HA_UI_TILE_COUNT 4

typedef struct {
    int x;
    int y;
    int width;
    int height;
} ha_ui_rect_t;

typedef struct {
    ha_ui_rect_t tiles[HA_UI_TILE_COUNT];
    ha_ui_rect_t portal;
    ha_ui_rect_t footer;
} ha_ui_dashboard_layout_t;

// Calculates the fixed two-column dashboard grid from the real display size.
// The result keeps every tile, portal panel, and footer inside the viewport.
bool ha_ui_dashboard_layout(int screen_width, int screen_height,
                            ha_ui_dashboard_layout_t *layout);

bool ha_ui_rect_contains(const ha_ui_rect_t *outer,
                         const ha_ui_rect_t *inner);
bool ha_ui_rect_overlaps(const ha_ui_rect_t *first,
                         const ha_ui_rect_t *second);
