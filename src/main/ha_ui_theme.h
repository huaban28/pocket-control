#pragma once

#include "lvgl.h"

#include <stdbool.h>
#include <stdint.h>

#define HA_UI_BG_TOP       0x081B21
#define HA_UI_BG_BOTTOM    0x0B252C
#define HA_UI_SURFACE      0x102E36
#define HA_UI_SURFACE_ALT  0x19414A
#define HA_UI_BORDER       0x33565B
#define HA_UI_TEXT         0xF7F9FF
#define HA_UI_TEXT_MUTED   0x9BAAC5
#define HA_UI_CYAN         0x5DE6C4
#define HA_UI_BLUE         0x3B82F6
#define HA_UI_VIOLET       0xABACFF
#define HA_UI_MAGENTA      0xF5AF60

typedef struct {
    lv_obj_t *battery_label;
    lv_obj_t *status_label;
    lv_obj_t *status_dot;
} ha_ui_header_t;

lv_obj_t *ha_ui_screen_create(void);
void ha_ui_header_create(lv_obj_t *screen, const char *title,
                         ha_ui_header_t *header);
void ha_ui_header_set_status(const ha_ui_header_t *header, const char *text,
                             uint32_t color);
void ha_ui_header_set_battery(const ha_ui_header_t *header, int percentage);
lv_obj_t *ha_ui_card_create(lv_obj_t *parent, int x, int y, int width,
                            int height);
void ha_ui_card_set_selected(lv_obj_t *card, bool selected, uint32_t accent);
lv_obj_t *ha_ui_accent_dot_create(lv_obj_t *parent, int x, int y,
                                  uint32_t color);
