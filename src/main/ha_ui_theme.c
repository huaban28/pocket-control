#include "ha_ui_theme.h"

#include <stdio.h>
#include <string.h>

static lv_obj_t *surface(lv_obj_t *parent, int x, int y, int width, int height)
{
    lv_obj_t *object = lv_obj_create(parent);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_size(object, width, height);
    lv_obj_set_style_pad_all(object, 0, 0);
    return object;
}

lv_obj_t *ha_ui_screen_create(void)
{
    lv_obj_t *screen = lv_obj_create(NULL);
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_all(screen, 0, 0);
    lv_obj_set_style_border_width(screen, 0, 0);
    lv_obj_set_style_bg_color(screen, lv_color_hex(HA_UI_BG_TOP), 0);
    lv_obj_set_style_bg_grad_dir(screen, LV_GRAD_DIR_NONE, 0);
    return screen;
}

void ha_ui_header_create(lv_obj_t *screen, const char *title,
                         ha_ui_header_t *header)
{
    if (!screen || !header) return;
    memset(header, 0, sizeof(*header));

    lv_obj_t *mark = surface(screen, 11, 13, 13, 13);
    lv_obj_set_style_radius(mark, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(mark, 0, 0);
    lv_obj_set_style_bg_color(mark, lv_color_hex(HA_UI_CYAN), 0);
    lv_obj_set_style_shadow_width(mark, 0, 0);

    lv_obj_t *heading = lv_label_create(screen);
    lv_obj_set_pos(heading, 31, 9);
    lv_obj_set_size(heading, 137, 24);
    lv_label_set_long_mode(heading, LV_LABEL_LONG_DOT);
    lv_label_set_text(heading, title ? title : "Home Assistant");
    lv_obj_set_style_text_font(heading, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(heading, lv_color_hex(HA_UI_TEXT), 0);

    lv_obj_t *battery = surface(screen, 174, 7, 55, 29);
    lv_obj_set_style_radius(battery, 15, 0);
    lv_obj_set_style_border_width(battery, 1, 0);
    lv_obj_set_style_border_color(battery, lv_color_hex(HA_UI_BORDER), 0);
    lv_obj_set_style_bg_color(battery, lv_color_hex(HA_UI_SURFACE_ALT), 0);

    header->battery_label = lv_label_create(battery);
    lv_obj_set_size(header->battery_label, 49, 18);
    lv_obj_center(header->battery_label);
    lv_label_set_long_mode(header->battery_label, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(header->battery_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(header->battery_label,
                                lv_color_hex(HA_UI_TEXT), 0);
    lv_label_set_text(header->battery_label, "--%");

    header->status_dot = surface(screen, 12, 50, 8, 8);
    lv_obj_set_style_radius(header->status_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(header->status_dot, 0, 0);

    header->status_label = lv_label_create(screen);
    lv_obj_set_pos(header->status_label, 28, 43);
    lv_obj_set_size(header->status_label, 200, 20);
    lv_label_set_long_mode(header->status_label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_color(header->status_label,
                                lv_color_hex(HA_UI_TEXT_MUTED), 0);
}

void ha_ui_header_set_status(const ha_ui_header_t *header, const char *text,
                             uint32_t color)
{
    if (!header) return;
    if (header->status_label) {
        lv_label_set_text(header->status_label, text ? text : "");
    }
    if (header->status_dot) {
        lv_obj_set_style_bg_color(header->status_dot, lv_color_hex(color), 0);
        lv_obj_set_style_shadow_width(header->status_dot, 0, 0);
    }
}

void ha_ui_header_set_battery(const ha_ui_header_t *header, int percentage)
{
    if (!header || !header->battery_label) return;
    if (percentage < 0) {
        lv_label_set_text(header->battery_label, "--%");
        return;
    }
    if (percentage > 100) percentage = 100;
    lv_label_set_text_fmt(header->battery_label, "%d%%", percentage);
}

lv_obj_t *ha_ui_card_create(lv_obj_t *parent, int x, int y, int width,
                            int height)
{
    lv_obj_t *card = surface(parent, x, y, width, height);
    lv_obj_set_style_radius(card, 16, 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(HA_UI_BORDER), 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(HA_UI_SURFACE), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_width(card, 0, 0);
    return card;
}

void ha_ui_card_set_selected(lv_obj_t *card, bool selected, uint32_t accent)
{
    if (!card) return;
    if (!selected) {
        lv_obj_set_style_bg_color(card, lv_color_hex(HA_UI_SURFACE), 0);
        lv_obj_set_style_bg_grad_dir(card, LV_GRAD_DIR_NONE, 0);
        lv_obj_set_style_border_color(card, lv_color_hex(HA_UI_BORDER), 0);
        lv_obj_set_style_border_width(card, 1, 0);
        lv_obj_set_style_outline_width(card, 0, 0);
        lv_obj_set_style_shadow_width(card, 0, 0);
        return;
    }

    // Flat fills require no transient gradient map during redraw.
    lv_obj_set_style_bg_color(card, lv_color_hex(0x164350), 0);
    lv_obj_set_style_bg_grad_dir(card, LV_GRAD_DIR_NONE, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(accent), 0);
    lv_obj_set_style_border_width(card, 2, 0);
    lv_obj_set_style_outline_width(card, 2, 0);
    lv_obj_set_style_outline_pad(card, 1, 0);
    lv_obj_set_style_outline_color(card, lv_color_hex(accent), 0);
    lv_obj_set_style_outline_opa(card, LV_OPA_60, 0);
    lv_obj_set_style_shadow_width(card, 0, 0);
}

lv_obj_t *ha_ui_accent_dot_create(lv_obj_t *parent, int x, int y,
                                  uint32_t color)
{
    lv_obj_t *dot = surface(parent, x, y, 7, 7);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(dot, 0, 0);
    lv_obj_set_style_bg_color(dot, lv_color_hex(color), 0);
    lv_obj_set_style_shadow_width(dot, 0, 0);
    return dot;
}
