#include "ha_ui_layout.h"

#include <string.h>

bool ha_ui_dashboard_layout(int screen_width, int screen_height,
                            ha_ui_dashboard_layout_t *layout)
{
    if (!layout || screen_width < 160 || screen_height < 240) return false;

    const int margin = 10;
    const int column_gap = 8;
    const int row_gap = 8;
    const int tile_top = 72;
    const int footer_height = 24;
    const int footer_bottom_margin = 10;
    const int content_footer_gap = 8;

    memset(layout, 0, sizeof(*layout));
    layout->footer = (ha_ui_rect_t) {
        .x = margin,
        .y = screen_height - footer_bottom_margin - footer_height,
        .width = screen_width - margin * 2,
        .height = footer_height,
    };

    int tile_area_height = layout->footer.y - content_footer_gap - tile_top;
    int tile_width = (layout->footer.width - column_gap) / 2;
    int tile_height = (tile_area_height - row_gap) / 2;
    if (tile_width <= 0 || tile_height <= 0) return false;

    for (size_t index = 0; index < HA_UI_TILE_COUNT; index++) {
        int column = (int)(index % 2);
        int row = (int)(index / 2);
        layout->tiles[index] = (ha_ui_rect_t) {
            .x = margin + column * (tile_width + column_gap),
            .y = tile_top + row * (tile_height + row_gap),
            .width = tile_width,
            .height = tile_height,
        };
    }
    layout->portal = (ha_ui_rect_t) {
        .x = margin,
        .y = tile_top,
        .width = layout->footer.width,
        .height = tile_area_height,
    };
    return true;
}

bool ha_ui_rect_contains(const ha_ui_rect_t *outer,
                         const ha_ui_rect_t *inner)
{
    if (!outer || !inner || outer->width < 0 || outer->height < 0 ||
        inner->width < 0 || inner->height < 0) {
        return false;
    }
    return inner->x >= outer->x && inner->y >= outer->y &&
           inner->x + inner->width <= outer->x + outer->width &&
           inner->y + inner->height <= outer->y + outer->height;
}

bool ha_ui_rect_overlaps(const ha_ui_rect_t *first,
                         const ha_ui_rect_t *second)
{
    if (!first || !second) return false;
    return first->x < second->x + second->width &&
           first->x + first->width > second->x &&
           first->y < second->y + second->height &&
           first->y + first->height > second->y;
}
