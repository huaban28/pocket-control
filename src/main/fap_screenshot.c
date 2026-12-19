#include "fap_screenshot.h"
#include "home_assistant_app.h"

#include "bsp_display.h"
#include "bsp_pins.h"
#include "fap_screenshot_protocol.h"

#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_log_write.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "lvgl_private.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define FAP_SCREENSHOT_WIDTH        BSP_LCD_W
#define FAP_SCREENSHOT_HEIGHT       BSP_LCD_H
#define FAP_SCREENSHOT_ROW_BYTES    (FAP_SCREENSHOT_WIDTH * 2u)
#define FAP_SCREENSHOT_PAYLOAD_SIZE \
    (FAP_SCREENSHOT_ROW_BYTES * FAP_SCREENSHOT_HEIGHT)
// Allow headroom for nested LVGL rendering during USB snapshots.
#define FAP_SCREENSHOT_TASK_STACK   8192
#define FAP_SCREENSHOT_TX_CHUNK     1024
#define FAP_SCREENSHOT_TILE_HEIGHT  12
#define FAP_SCREENSHOT_TILE_BYTES   \
    (FAP_SCREENSHOT_ROW_BYTES * FAP_SCREENSHOT_TILE_HEIGHT)

static const char *TAG = "fap_capture";
static TaskHandle_t s_task;

static int discard_log(const char *format, va_list arguments)
{
    (void)format;
    (void)arguments;
    return 0;
}

static bool write_all(const void *data, size_t length)
{
    const uint8_t *cursor = data;
    while (length > 0) {
        size_t chunk = length > FAP_SCREENSHOT_TX_CHUNK ?
            FAP_SCREENSHOT_TX_CHUNK : length;
        int written = usb_serial_jtag_write_bytes(
            cursor, chunk, pdMS_TO_TICKS(2000));
        if (written <= 0) return false;
        cursor += (size_t)written;
        length -= (size_t)written;
    }
    return true;
}

static void write_error(const char *reason)
{
    char message[96];
    int length = snprintf(message, sizeof(message),
                          "FAP_SCREENSHOT_ERROR %s\n", reason);
    if (length > 0) {
        write_all(message, (size_t)length < sizeof(message) ?
                            (size_t)length : sizeof(message) - 1);
    }
}

static bool render_tile(lv_obj_t *screen, uint8_t *pixels,
                        uint32_t y, uint32_t height,
                        uint32_t *stride_out)
{
    if (!screen || !pixels || !stride_out || height == 0 ||
        height > FAP_SCREENSHOT_TILE_HEIGHT ||
        y + height > FAP_SCREENSHOT_HEIGHT) {
        return false;
    }

    lv_draw_buf_t draw_buf;
    if (lv_draw_buf_init(&draw_buf, FAP_SCREENSHOT_WIDTH, height,
                         LV_COLOR_FORMAT_RGB565, LV_STRIDE_AUTO,
                         pixels, FAP_SCREENSHOT_TILE_BYTES) != LV_RESULT_OK) {
        return false;
    }
    lv_draw_buf_clear(&draw_buf, NULL);

    lv_area_t area = {
        .x1 = 0,
        .y1 = (int32_t)y,
        .x2 = FAP_SCREENSHOT_WIDTH - 1,
        .y2 = (int32_t)(y + height - 1),
    };
    lv_layer_t layer;
    lv_layer_init(&layer);
    layer.draw_buf = &draw_buf;
    layer.buf_area = area;
    layer.color_format = LV_COLOR_FORMAT_RGB565;
    layer._clip_area = area;
    layer.phy_clip_area = area;

    // LVGL's public snapshot helper reshapes its destination to the full
    // object, which is too large for this device while networking is active.
    // Reuse the same pinned LVGL 9 draw path one small horizontal tile at a
    // time, keeping RAM bounded without altering the live screen.
    lv_draw_unit_send_event(NULL, LV_EVENT_CHILD_CREATED, &layer);
    lv_display_t *display = lv_obj_get_display(screen);
    lv_display_t *previous_display = lv_refr_get_disp_refreshing();
    lv_layer_t *previous_layer = display->layer_head;
    display->layer_head = &layer;
    lv_refr_set_disp_refreshing(display);

    lv_obj_redraw(&layer, screen);
    layer.all_tasks_added = true;
    while (layer.draw_task_head) {
        lv_draw_dispatch_wait_for_request();
        lv_draw_dispatch();
    }

    display->layer_head = previous_layer;
    lv_refr_set_disp_refreshing(previous_display);
    lv_draw_unit_send_event(NULL, LV_EVENT_SCREEN_LOAD_START, &layer);
    lv_draw_unit_send_event(NULL, LV_EVENT_CHILD_DELETED, &layer);

    *stride_out = draw_buf.header.stride;
    return draw_buf.header.w == FAP_SCREENSHOT_WIDTH &&
           draw_buf.header.h == height &&
           draw_buf.header.stride >= FAP_SCREENSHOT_ROW_BYTES;
}

static void send_snapshot(void)
{
    // The screenshot is intentionally transient and rendered in small tiles;
    // no full framebuffer is retained in RAM or persistent storage.
    uint8_t *pixels = heap_caps_aligned_alloc(
        LV_DRAW_BUF_ALIGN, FAP_SCREENSHOT_TILE_BYTES, MALLOC_CAP_8BIT);
    if (!pixels) {
        ESP_LOGW(TAG, "snapshot allocation failed: free=%u largest=%u",
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
        write_error("no_memory");
        return;
    }
    if (!bsp_lvgl_lock(3000)) {
        heap_caps_free(pixels);
        write_error("capture_failed");
        return;
    }

    if (home_assistant_pin_private()) {
        bsp_lvgl_unlock();
        heap_caps_free(pixels);
        write_error("private");
        return;
    }
    char header[96];
    int header_length = snprintf(
        header, sizeof(header),
        "FAP_SCREENSHOT_V1 %u %u RGB565LE %u\n",
        (unsigned)FAP_SCREENSHOT_WIDTH,
        (unsigned)FAP_SCREENSHOT_HEIGHT,
        (unsigned)FAP_SCREENSHOT_PAYLOAD_SIZE);

    // Suppress ESP_LOG output only for the bounded binary transfer so no log
    // line can corrupt the framebuffer payload. Runtime state is unchanged.
    vprintf_like_t previous_logger = esp_log_set_vprintf(discard_log);
    bool sent = header_length > 0 && (size_t)header_length < sizeof(header) &&
                write_all(header, (size_t)header_length);
    for (uint32_t y = 0; sent && y < FAP_SCREENSHOT_HEIGHT;
         y += FAP_SCREENSHOT_TILE_HEIGHT) {
        uint32_t height = FAP_SCREENSHOT_HEIGHT - y;
        if (height > FAP_SCREENSHOT_TILE_HEIGHT) {
            height = FAP_SCREENSHOT_TILE_HEIGHT;
        }
        uint32_t stride = 0;
        sent = render_tile(lv_screen_active(), pixels, y, height, &stride);
        if (sent && stride == FAP_SCREENSHOT_ROW_BYTES) {
            sent = write_all(pixels, height * FAP_SCREENSHOT_ROW_BYTES);
        } else if (sent) {
            for (uint32_t row = 0; sent && row < height; row++) {
                sent = write_all(pixels + row * stride,
                                 FAP_SCREENSHOT_ROW_BYTES);
            }
        }
    }
    usb_serial_jtag_wait_tx_done(pdMS_TO_TICKS(5000));
    esp_log_set_vprintf(previous_logger);
    bsp_lvgl_unlock();
    heap_caps_free(pixels);

    if (!sent) ESP_LOGW(TAG, "screenshot transfer ended early");
}

static void screenshot_task(void *argument)
{
    (void)argument;
    fap_screenshot_parser_t parser;
    fap_screenshot_parser_reset(&parser);

    while (true) {
        uint8_t input[32];
        int received = usb_serial_jtag_read_bytes(
            input, sizeof(input), pdMS_TO_TICKS(1000));
        for (int index = 0; index < received; index++) {
            if (fap_screenshot_parser_feed(&parser, input[index])) {
                send_snapshot();
            }
        }
    }
}

esp_err_t fap_screenshot_start(void)
{
    if (s_task) return ESP_OK;

    if (!usb_serial_jtag_is_driver_installed()) {
        usb_serial_jtag_driver_config_t config = {
            .tx_buffer_size = 4096,
            .rx_buffer_size = 256,
        };
        esp_err_t error = usb_serial_jtag_driver_install(&config);
        if (error != ESP_OK) return error;
        usb_serial_jtag_vfs_use_driver();
    }

    if (xTaskCreate(screenshot_task, "fap_screenshot",
                    FAP_SCREENSHOT_TASK_STACK, NULL, 2, &s_task) != pdPASS) {
        s_task = NULL;
        return ESP_ERR_NO_MEM;
    }
    ESP_LOGI(TAG, "FAP_SCREENSHOT_V1 ready");
    return ESP_OK;
}
