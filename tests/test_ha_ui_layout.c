#include "ha_ui_layout.h"

#include <assert.h>

int main(void)
{
    ha_ui_dashboard_layout_t layout;
    assert(ha_ui_dashboard_layout(240, 320, &layout));

    const ha_ui_rect_t screen = { .x = 0, .y = 0, .width = 240, .height = 320 };
    for (size_t index = 0; index < HA_UI_TILE_COUNT; index++) {
        assert(ha_ui_rect_contains(&screen, &layout.tiles[index]));
        assert(!ha_ui_rect_overlaps(&layout.tiles[index], &layout.footer));
        for (size_t other = index + 1; other < HA_UI_TILE_COUNT; other++) {
            assert(!ha_ui_rect_overlaps(&layout.tiles[index],
                                        &layout.tiles[other]));
        }
    }
    assert(ha_ui_rect_contains(&screen, &layout.portal));
    assert(ha_ui_rect_contains(&screen, &layout.footer));
    assert(!ha_ui_rect_overlaps(&layout.portal, &layout.footer));

    assert(layout.tiles[0].x == 10);
    assert(layout.tiles[0].y == 72);
    assert(layout.tiles[0].width == 106);
    assert(layout.tiles[0].height == 99);
    assert(layout.tiles[3].x + layout.tiles[3].width == 230);
    assert(layout.tiles[3].y + layout.tiles[3].height == 278);

    assert(!ha_ui_dashboard_layout(159, 320, &layout));
    assert(!ha_ui_dashboard_layout(240, 239, &layout));
    assert(!ha_ui_dashboard_layout(240, 320, NULL));
    return 0;
}
