#include "ha_provisioning_app.h"

#include "bsp_battery.h"
#include "bsp_display.h"
#include "demo_radio.h"
#include "ha_config.h"
#include "ha_config_store.h"
#include "ha_provisioning_protocol.h"
#include "ha_ui_theme.h"

#include "cJSON.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "host/ble_gap.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "lvgl.h"
#include "mbedtls/gcm.h"
#include "mbedtls/sha256.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *TAG = "ha_provision";
static const char *DEVICE_NAME = "Folo HA";
static const char *KEY_CONTEXT = "AI-PASSPORT-HA-V1";

#define HA_PROVISION_INFO_SIZE       17
#define HA_PROVISION_SALT_SIZE       16
#define HA_PROVISION_CODE_RAW_SIZE   12
#define HA_PROVISION_CODE_SHOWN_SIZE 15
#define HA_PROVISION_IV_SIZE         12
#define HA_PROVISION_TAG_SIZE        16
#define HA_PROVISION_WINDOW_MS       (10 * 60 * 1000)

typedef enum {
    PROVISION_STATUS_STARTING = 0,
    PROVISION_STATUS_READY,
    PROVISION_STATUS_CONNECTED,
    PROVISION_STATUS_RECEIVING,
    PROVISION_STATUS_PROCESSING,
    PROVISION_STATUS_SAVED,
    PROVISION_STATUS_BAD_CODE,
    PROVISION_STATUS_INVALID_CONFIG,
    PROVISION_STATUS_STORAGE_ERROR,
    PROVISION_STATUS_PROTOCOL_ERROR,
    PROVISION_STATUS_EXPIRED,
    PROVISION_STATUS_BLE_ERROR,
} provision_status_t;

static const ble_uuid128_t s_service_uuid =
    BLE_UUID128_INIT(0x00, 0x00, 0x68, 0x7f, 0xec, 0x55, 0xe7, 0xae,
                     0x84, 0x4a, 0x7a, 0x9c, 0x00, 0xc1, 0xf0, 0x8d);
static const ble_uuid128_t s_info_uuid =
    BLE_UUID128_INIT(0x01, 0x00, 0x68, 0x7f, 0xec, 0x55, 0xe7, 0xae,
                     0x84, 0x4a, 0x7a, 0x9c, 0x00, 0xc1, 0xf0, 0x8d);
static const ble_uuid128_t s_rx_uuid =
    BLE_UUID128_INIT(0x02, 0x00, 0x68, 0x7f, 0xec, 0x55, 0xe7, 0xae,
                     0x84, 0x4a, 0x7a, 0x9c, 0x00, 0xc1, 0xf0, 0x8d);
static const ble_uuid128_t s_status_uuid =
    BLE_UUID128_INIT(0x03, 0x00, 0x68, 0x7f, 0xec, 0x55, 0xe7, 0xae,
                     0x84, 0x4a, 0x7a, 0x9c, 0x00, 0xc1, 0xf0, 0x8d);

static lv_obj_t *s_screen;
static ha_ui_header_t s_header;
static lv_timer_t *s_ui_timer;
static unsigned s_battery_tick;

static volatile provision_status_t s_status;
static ha_provision_rx_t s_receiver;
static uint8_t s_info[HA_PROVISION_INFO_SIZE];
static char s_code_raw[HA_PROVISION_CODE_RAW_SIZE + 1];
static char s_code_shown[HA_PROVISION_CODE_SHOWN_SIZE + 1];
static TaskHandle_t s_worker_task;
static SemaphoreHandle_t s_host_stopped;
static uint8_t s_addr_type;
static uint16_t s_status_handle;
static bool s_nimble_initialized;
static bool s_active;
static bool s_processing;

static int gap_event(struct ble_gap_event *event, void *arg);

static const char *status_protocol_text(provision_status_t status)
{
    switch (status) {
    case PROVISION_STATUS_STARTING: return "starting";
    case PROVISION_STATUS_READY: return "ready";
    case PROVISION_STATUS_CONNECTED: return "connected";
    case PROVISION_STATUS_RECEIVING: return "receiving";
    case PROVISION_STATUS_PROCESSING: return "processing";
    case PROVISION_STATUS_SAVED: return "saved";
    case PROVISION_STATUS_BAD_CODE: return "bad_code";
    case PROVISION_STATUS_INVALID_CONFIG: return "invalid_config";
    case PROVISION_STATUS_STORAGE_ERROR: return "storage_error";
    case PROVISION_STATUS_PROTOCOL_ERROR: return "protocol_error";
    case PROVISION_STATUS_EXPIRED: return "expired";
    case PROVISION_STATUS_BLE_ERROR: return "ble_error";
    default: return "error";
    }
}

static const char *status_display_text(provision_status_t status)
{
    switch (status) {
    case PROVISION_STATUS_STARTING: return "Starting Bluetooth";
    case PROVISION_STATUS_READY: return "Ready  Open pairing page";
    case PROVISION_STATUS_CONNECTED: return "Browser connected";
    case PROVISION_STATUS_RECEIVING: return "Receiving configuration";
    case PROVISION_STATUS_PROCESSING: return "Checking configuration";
    case PROVISION_STATUS_SAVED: return "Saved  Restarting";
    case PROVISION_STATUS_BAD_CODE: return "Code mismatch  Try again";
    case PROVISION_STATUS_INVALID_CONFIG: return "Invalid fields  Check page";
    case PROVISION_STATUS_STORAGE_ERROR: return "Unable to save configuration";
    case PROVISION_STATUS_PROTOCOL_ERROR: return "Transfer error  Reconnect";
    case PROVISION_STATUS_EXPIRED: return "Code expired  Press OK";
    case PROVISION_STATUS_BLE_ERROR: return "Bluetooth failed  Press OK";
    default: return "Setup unavailable";
    }
}

static uint32_t status_display_color(provision_status_t status)
{
    switch (status) {
    case PROVISION_STATUS_READY:
    case PROVISION_STATUS_STARTING:
        return HA_UI_VIOLET;
    case PROVISION_STATUS_CONNECTED:
    case PROVISION_STATUS_RECEIVING:
    case PROVISION_STATUS_PROCESSING:
        return HA_UI_BLUE;
    case PROVISION_STATUS_SAVED:
        return HA_UI_CYAN;
    case PROVISION_STATUS_BAD_CODE:
    case PROVISION_STATUS_INVALID_CONFIG:
    case PROVISION_STATUS_STORAGE_ERROR:
    case PROVISION_STATUS_PROTOCOL_ERROR:
    case PROVISION_STATUS_EXPIRED:
    case PROVISION_STATUS_BLE_ERROR:
    default:
        return HA_UI_MAGENTA;
    }
}

static void set_status(provision_status_t status)
{
    s_status = status;
    if (s_status_handle != 0 && s_nimble_initialized) {
        ble_gatts_chr_updated(s_status_handle);
    }
}

static int gatt_access(uint16_t conn_handle, uint16_t attr_handle,
                       struct ble_gatt_access_ctxt *context, void *arg)
{
    (void)conn_handle;
    (void)arg;
    if (context->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        if (ble_uuid_cmp(context->chr->uuid, &s_info_uuid.u) == 0) {
            return os_mbuf_append(context->om, s_info, sizeof(s_info)) == 0 ?
                0 : BLE_ATT_ERR_INSUFFICIENT_RES;
        }
        if (attr_handle == s_status_handle) {
            const char *text = status_protocol_text(s_status);
            return os_mbuf_append(context->om, text, strlen(text)) == 0 ?
                0 : BLE_ATT_ERR_INSUFFICIENT_RES;
        }
    }
    if (context->op == BLE_GATT_ACCESS_OP_WRITE_CHR &&
        ble_uuid_cmp(context->chr->uuid, &s_rx_uuid.u) == 0) {
        if (s_processing) return BLE_ATT_ERR_WRITE_NOT_PERMITTED;
        uint16_t frame_length = OS_MBUF_PKTLEN(context->om);
        if (frame_length == 0 || frame_length > HA_PROVISION_FRAME_MAX) {
            set_status(PROVISION_STATUS_PROTOCOL_ERROR);
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        }
        uint8_t frame[HA_PROVISION_FRAME_MAX];
        if (ble_hs_mbuf_to_flat(context->om, frame, sizeof(frame), NULL) != 0) {
            set_status(PROVISION_STATUS_PROTOCOL_ERROR);
            return BLE_ATT_ERR_UNLIKELY;
        }
        ha_provision_rx_result_t result =
            ha_provision_rx_accept(&s_receiver, frame, frame_length);
        memset(frame, 0, sizeof(frame));
        if (result == HA_PROVISION_RX_COMPLETE) {
            // Freeze the shared receiver until the worker has authenticated
            // and copied its content; disconnects and new writes cannot race
            // the AES-GCM operation.
            s_processing = true;
            set_status(PROVISION_STATUS_PROCESSING);
            if (s_worker_task) xTaskNotifyGive(s_worker_task);
            return 0;
        }
        if (result == HA_PROVISION_RX_MORE) {
            set_status(PROVISION_STATUS_RECEIVING);
            return 0;
        }
        set_status(PROVISION_STATUS_PROTOCOL_ERROR);
        ha_provision_rx_reset(&s_receiver);
        return BLE_ATT_ERR_UNLIKELY;
    }
    return BLE_ATT_ERR_UNLIKELY;
}

static const struct ble_gatt_svc_def s_services[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &s_service_uuid.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = &s_info_uuid.u,
                .access_cb = gatt_access,
                .flags = BLE_GATT_CHR_F_READ,
            },
            {
                .uuid = &s_rx_uuid.u,
                .access_cb = gatt_access,
                .flags = BLE_GATT_CHR_F_WRITE,
            },
            {
                .uuid = &s_status_uuid.u,
                .access_cb = gatt_access,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &s_status_handle,
            },
            { 0 },
        },
    },
    { 0 },
};

static int advertise(void)
{
    if (!s_active) return 0;
    struct ble_hs_adv_fields fields = { 0 };
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.name = (const uint8_t *)DEVICE_NAME;
    fields.name_len = strlen(DEVICE_NAME);
    fields.name_is_complete = 1;
    fields.uuids128 = &s_service_uuid;
    fields.num_uuids128 = 1;
    fields.uuids128_is_complete = 1;
    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) return rc;

    struct ble_gap_adv_params params = { 0 };
    params.conn_mode = BLE_GAP_CONN_MODE_UND;
    params.disc_mode = BLE_GAP_DISC_MODE_GEN;
    return ble_gap_adv_start(s_addr_type, NULL, BLE_HS_FOREVER, &params,
                             gap_event, NULL);
}

static int gap_event(struct ble_gap_event *event, void *arg)
{
    (void)arg;
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0) {
            set_status(PROVISION_STATUS_CONNECTED);
        } else if (advertise() != 0) {
            set_status(PROVISION_STATUS_BLE_ERROR);
        }
        return 0;
    case BLE_GAP_EVENT_DISCONNECT:
        if (!s_processing) ha_provision_rx_reset(&s_receiver);
        if (s_active && advertise() == 0) {
            set_status(PROVISION_STATUS_READY);
        }
        return 0;
    case BLE_GAP_EVENT_ADV_COMPLETE:
        if (s_active && advertise() != 0) {
            set_status(PROVISION_STATUS_BLE_ERROR);
        }
        return 0;
    default:
        return 0;
    }
}

static void on_reset(int reason)
{
    ESP_LOGE(TAG, "NimBLE reset: %d", reason);
    set_status(PROVISION_STATUS_BLE_ERROR);
}

static void on_sync(void)
{
    int rc = ble_hs_util_ensure_addr(0);
    if (rc == 0) rc = ble_hs_id_infer_auto(0, &s_addr_type);
    if (rc == 0) rc = advertise();
    set_status(rc == 0 ? PROVISION_STATUS_READY : PROVISION_STATUS_BLE_ERROR);
}

static void host_task(void *argument)
{
    (void)argument;
    nimble_port_run();
    if (s_host_stopped) xSemaphoreGive(s_host_stopped);
    nimble_port_freertos_deinit();
}

static esp_err_t ble_start(void)
{
    esp_err_t error = demo_radio_nvs_prepare();
    if (error != ESP_OK) return error;
    error = nimble_port_init();
    if (error != ESP_OK) return error;
    s_nimble_initialized = true;

    s_host_stopped = xSemaphoreCreateBinary();
    if (!s_host_stopped) return ESP_ERR_NO_MEM;
    ble_svc_gap_init();
    ble_svc_gatt_init();
    int rc = ble_svc_gap_device_name_set(DEVICE_NAME);
    if (rc == 0) rc = ble_gatts_count_cfg(s_services);
    if (rc == 0) rc = ble_gatts_add_svcs(s_services);
    if (rc != 0) return ESP_FAIL;

    ble_hs_cfg.reset_cb = on_reset;
    ble_hs_cfg.sync_cb = on_sync;
    s_active = true;
    nimble_port_freertos_init(host_task);
    return ESP_OK;
}

static void generate_session(void)
{
    static const char HEX[] = "0123456789ABCDEF";
    uint8_t random_code[HA_PROVISION_CODE_RAW_SIZE];
    esp_fill_random(s_info + 1, HA_PROVISION_SALT_SIZE);
    esp_fill_random(random_code, sizeof(random_code));
    s_info[0] = HA_PROVISION_PROTOCOL_VERSION;
    for (size_t i = 0; i < sizeof(random_code); i++) {
        s_code_raw[i] = HEX[random_code[i] & 0x0f];
    }
    s_code_raw[sizeof(random_code)] = '\0';
    snprintf(s_code_shown, sizeof(s_code_shown), "%.4s-%.4s-%.4s",
             s_code_raw, s_code_raw + 4, s_code_raw + 8);
    memset(random_code, 0, sizeof(random_code));
}

static bool copy_json_string(cJSON *root, const char *name,
                             char *destination, size_t destination_size)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(root, name);
    if (!cJSON_IsString(item) || !item->valuestring) return false;
    size_t length = strlen(item->valuestring);
    if (length >= destination_size) return false;
    memcpy(destination, item->valuestring, length + 1);
    return true;
}

static bool parse_config_json(char *json, ha_config_t *config)
{
    cJSON *root = cJSON_Parse(json);
    if (!root) return false;
    memset(config, 0, sizeof(*config));
    cJSON *version = cJSON_GetObjectItemCaseSensitive(root, "version");
    bool valid = cJSON_IsNumber(version) && version->valueint == 1 &&
        copy_json_string(root, "wifi_ssid", config->wifi_ssid,
                         sizeof(config->wifi_ssid)) &&
        copy_json_string(root, "wifi_password", config->wifi_password,
                         sizeof(config->wifi_password)) &&
        copy_json_string(root, "ha_url", config->base_url,
                         sizeof(config->base_url)) &&
        copy_json_string(root, "ha_token", config->access_token,
                         sizeof(config->access_token));
    cJSON *entities = cJSON_GetObjectItemCaseSensitive(root, "entities");
    if (!cJSON_IsArray(entities) || cJSON_GetArraySize(entities) >
        HA_CONFIG_MAX_ENTITIES) {
        valid = false;
    }
    if (valid) {
        int index = 0;
        cJSON *item = NULL;
        cJSON_ArrayForEach(item, entities) {
            if (!cJSON_IsString(item) || !item->valuestring ||
                strlen(item->valuestring) >= HA_CONFIG_ENTITY_ID_SIZE) {
                valid = false;
                break;
            }
            strcpy(config->entity_ids[index++], item->valuestring);
        }
    }
    if (valid) valid = ha_config_validate(config) == HA_CONFIG_OK;
    cJSON_Delete(root);
    return valid;
}

static provision_status_t process_packet(void)
{
    const uint8_t *packet = s_receiver.packet;
    size_t packet_length = s_receiver.received_length;
    if (packet_length < 1 + HA_PROVISION_IV_SIZE + HA_PROVISION_TAG_SIZE ||
        packet[0] != HA_PROVISION_PROTOCOL_VERSION) {
        return PROVISION_STATUS_PROTOCOL_ERROR;
    }

    uint8_t key_material[64] = { 0 };
    size_t context_length = strlen(KEY_CONTEXT);
    memcpy(key_material, KEY_CONTEXT, context_length);
    memcpy(key_material + context_length, s_info + 1, HA_PROVISION_SALT_SIZE);
    memcpy(key_material + context_length + HA_PROVISION_SALT_SIZE,
           s_code_raw, HA_PROVISION_CODE_RAW_SIZE);
    uint8_t key[32];
    if (mbedtls_sha256(key_material,
                       context_length + HA_PROVISION_SALT_SIZE +
                           HA_PROVISION_CODE_RAW_SIZE,
                       key, 0) != 0) {
        memset(key_material, 0, sizeof(key_material));
        return PROVISION_STATUS_BAD_CODE;
    }
    memset(key_material, 0, sizeof(key_material));

    size_t ciphertext_length = packet_length - 1 - HA_PROVISION_IV_SIZE -
        HA_PROVISION_TAG_SIZE;
    uint8_t *plaintext = calloc(1, ciphertext_length + 1);
    if (!plaintext) {
        memset(key, 0, sizeof(key));
        return PROVISION_STATUS_STORAGE_ERROR;
    }
    const uint8_t *iv = packet + 1;
    const uint8_t *ciphertext = iv + HA_PROVISION_IV_SIZE;
    const uint8_t *tag = ciphertext + ciphertext_length;
    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    int result = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES,
                                    key, sizeof(key) * 8);
    if (result == 0) {
        result = mbedtls_gcm_auth_decrypt(
            &gcm, ciphertext_length, iv, HA_PROVISION_IV_SIZE,
            NULL, 0, tag, HA_PROVISION_TAG_SIZE, ciphertext, plaintext);
    }
    mbedtls_gcm_free(&gcm);
    memset(key, 0, sizeof(key));
    if (result != 0) {
        memset(plaintext, 0, ciphertext_length + 1);
        free(plaintext);
        return PROVISION_STATUS_BAD_CODE;
    }

    ha_config_t config;
    bool valid = parse_config_json((char *)plaintext, &config);
    memset(plaintext, 0, ciphertext_length + 1);
    free(plaintext);
    if (!valid) {
        memset(&config, 0, sizeof(config));
        return PROVISION_STATUS_INVALID_CONFIG;
    }
    esp_err_t error = ha_config_store_save(&config);
    memset(&config, 0, sizeof(config));
    return error == ESP_OK ? PROVISION_STATUS_SAVED :
                             PROVISION_STATUS_STORAGE_ERROR;
}

static void provisioning_worker(void *argument)
{
    (void)argument;
    TickType_t deadline = xTaskGetTickCount() +
        pdMS_TO_TICKS(HA_PROVISION_WINDOW_MS);
    while (s_active) {
        TickType_t now = xTaskGetTickCount();
        if (now >= deadline) break;
        if (ulTaskNotifyTake(pdTRUE, deadline - now) == 0) break;
        provision_status_t result = process_packet();
        ha_provision_rx_reset(&s_receiver);
        s_processing = false;
        set_status(result);
        if (result == PROVISION_STATUS_SAVED) {
            vTaskDelay(pdMS_TO_TICKS(1200));
            esp_restart();
        }
    }
    s_active = false;
    ble_gap_adv_stop();
    memset(s_code_raw, 0, sizeof(s_code_raw));
    set_status(PROVISION_STATUS_EXPIRED);
    s_worker_task = NULL;
    vTaskDelete(NULL);
}

static void ui_tick(lv_timer_t *timer)
{
    (void)timer;
    ha_ui_header_set_status(&s_header, status_display_text(s_status),
                            status_display_color(s_status));
    s_battery_tick++;
    if (s_battery_tick >= 20 && s_header.battery_label) {
        s_battery_tick = 0;
        ha_ui_header_set_battery(&s_header, bsp_battery_soc());
    }
}

void ha_provisioning_app_start(void)
{
    generate_session();
    ha_provision_rx_reset(&s_receiver);
    s_status = PROVISION_STATUS_STARTING;
    s_active = true;
    s_processing = false;
    s_battery_tick = 0;

    s_screen = ha_ui_screen_create();
    ha_ui_header_create(s_screen, "Device setup", &s_header);
    ha_ui_header_set_status(&s_header, status_display_text(s_status),
                            status_display_color(s_status));
    ha_ui_header_set_battery(&s_header, bsp_battery_soc());
    lv_obj_t *panel = ha_ui_card_create(s_screen, 10, 76, 220, 228);
    lv_obj_set_style_bg_color(panel, lv_color_hex(HA_UI_SURFACE_ALT), 0);

    lv_obj_t *instructions = lv_label_create(panel);
    lv_obj_set_pos(instructions, 12, 18);
    lv_obj_set_width(instructions, 196);
    lv_obj_set_style_text_align(instructions, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(instructions, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(instructions, lv_color_hex(HA_UI_TEXT), 0);
    lv_label_set_text(instructions, "Open pairing page\nSelect Folo HA");

    lv_obj_t *caption = lv_label_create(panel);
    lv_obj_set_pos(caption, 12, 73);
    lv_obj_set_width(caption, 196);
    lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(caption, lv_color_hex(HA_UI_TEXT_MUTED), 0);
    lv_label_set_text(caption, "PAIRING CODE");

    lv_obj_t *code_card = ha_ui_card_create(panel, 12, 98, 196, 54);
    ha_ui_card_set_selected(code_card, true, HA_UI_BLUE);
    lv_obj_t *code = lv_label_create(code_card);
    lv_obj_set_width(code, 184);
    lv_obj_set_style_text_align(code, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(code, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(code, lv_color_hex(HA_UI_TEXT), 0);
    lv_label_set_text(code, s_code_shown);
    lv_obj_center(code);

    lv_obj_t *session = lv_label_create(panel);
    lv_obj_set_pos(session, 12, 180);
    lv_obj_set_size(session, 196, 22);
    lv_label_set_long_mode(session, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(session, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(session, lv_color_hex(HA_UI_TEXT_MUTED), 0);
    lv_label_set_text(session, "Web Bluetooth  10 minute session");

    lv_screen_load(s_screen);
    s_ui_timer = lv_timer_create(ui_tick, 250, NULL);

    BaseType_t task_created = xTaskCreate(provisioning_worker, "ha_provision",
                                          6144, NULL, 4, &s_worker_task);
    if (task_created != pdPASS || ble_start() != ESP_OK) {
        s_active = false;
        set_status(PROVISION_STATUS_BLE_ERROR);
    }
}

void ha_provisioning_app_stop(void)
{
    s_active = false;
    if (s_ui_timer) {
        lv_timer_delete(s_ui_timer);
        s_ui_timer = NULL;
    }
    if (s_nimble_initialized) {
        ble_gap_adv_stop();
        int rc = nimble_port_stop();
        if (rc == 0 && s_host_stopped) {
            xSemaphoreTake(s_host_stopped, pdMS_TO_TICKS(2000));
            nimble_port_deinit();
            s_nimble_initialized = false;
        }
    }
    if (s_host_stopped) {
        vSemaphoreDelete(s_host_stopped);
        s_host_stopped = NULL;
    }
    if (s_screen) {
        lv_obj_delete(s_screen);
        s_screen = NULL;
    }
    memset(&s_header, 0, sizeof(s_header));
    memset(s_code_raw, 0, sizeof(s_code_raw));
    memset(&s_receiver, 0, sizeof(s_receiver));
}

bool ha_provisioning_app_key(bsp_btn_t btn, bsp_btn_ev_t event)
{
    if (btn != BSP_BTN_OK ||
        (event != BSP_BTN_CLICK && event != BSP_BTN_LONG)) {
        return false;
    }
    return s_status == PROVISION_STATUS_EXPIRED ||
           s_status == PROVISION_STATUS_BLE_ERROR;
}
