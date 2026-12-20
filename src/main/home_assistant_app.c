#include "home_assistant_app.h"

#include "bsp_battery.h"
#include "bsp_display.h"
#include "demo_radio.h"
#include "ha_captive_portal.h"
#include "ha_config.h"
#include "ha_dashboard_model.h"
#include "ha_ui_layout.h"
#include "ha_ui_theme.h"
#include "overview.h"
#include <stdatomic.h>
#include "esp_sleep.h"
#include "esp_attr.h"
#include "esp_system.h"
#include "driver/gpio.h"
#include "driver/usb_serial_jtag.h"
#include "power_policy.h"

#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lvgl.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *TAG = "ha_dashboard";

LV_FONT_DECLARE(lv_font_ha_cn_16);

#define HA_MAX_ENTITIES       HA_CONFIG_MAX_ENTITIES
#define HA_ENTITY_ID_SIZE     HA_CONFIG_ENTITY_ID_SIZE
#define HA_FRIENDLY_NAME_SIZE 48
#define HA_STATE_SIZE         32
#define HA_UNIT_SIZE          16
#define HA_URL_SIZE           320
#define HA_RESPONSE_SIZE      4096
#define HA_PROBE_RESPONSE_SIZE 384
#define HA_UI_QUEUE_LENGTH    8
#define HA_ACTION_QUEUE_LENGTH 4
#define HA_WIFI_CONNECTED_BIT BIT0
#define HA_WIFI_FAILED_BIT    BIT1
#define HA_STOP_BIT           BIT2
#define HA_RECHECK_BIT        BIT3
#define HA_AUTH_AP_SSID_SIZE  33
#define HA_AUTH_AP_PASSWORD_SIZE 9
#define HA_AUTH_AP_MAX_CLIENTS 1
#define HA_CAPTIVE_RECHECK_MS 3000
#define DHCPS_OFFER_DNS       0x02

typedef enum {
    HA_STATUS_CONFIG_REQUIRED = 0,
    HA_STATUS_WIFI_CONNECTING,
    HA_STATUS_CHECKING_NETWORK,
    HA_STATUS_PORTAL_REQUIRED,
    HA_STATUS_PORTAL_AUTHORIZED,
    HA_STATUS_SYNCING,
    HA_STATUS_ONLINE,
    HA_STATUS_WIFI_OFFLINE,
    HA_STATUS_AUTH_FAILED,
    HA_STATUS_HA_UNAVAILABLE,
    HA_STATUS_STALE,
    HA_STATUS_LINK_WAIT, HA_STATUS_LINK_LIVE, HA_STATUS_LINK_ERROR,
    HA_STATUS_RESPONSE_TOO_LARGE,
    HA_STATUS_INVALID_RESPONSE,
    HA_STATUS_SENDING,
    HA_STATUS_READ_ONLY,
} ha_status_t;

typedef struct {
    size_t index;
    char name[HA_FRIENDLY_NAME_SIZE];
    char state[HA_STATE_SIZE];
    char unit[HA_UNIT_SIZE];
    bool available;
} ha_entity_update_t;

typedef enum {
    HA_UI_EVENT_STATUS = 0,
    HA_UI_EVENT_ENTITY,
} ha_ui_event_kind_t;

typedef struct {
    ha_ui_event_kind_t kind;
    union {
        ha_status_t status;
        ha_entity_update_t entity;
    } data;
} ha_ui_event_t;

typedef enum {
    HA_ACTION_TOGGLE = 0,
    HA_ACTION_REFRESH,
    HA_ACTION_ROOM,
    HA_ACTION_ALL_OFF,
} ha_action_kind_t;

typedef struct {
    ha_action_kind_t kind;
    size_t index;
    unsigned ticket, offset;
    TickType_t queued_at;
    char target[HA_ENTITY_ID_SIZE];
} ha_action_t;

typedef struct {
    char id[HA_ENTITY_ID_SIZE];
    char name[HA_FRIENDLY_NAME_SIZE];
    char state[HA_STATE_SIZE];
    char unit[HA_UNIT_SIZE];
    ha_entity_kind_t kind;
    bool loaded;
    bool available;
} ha_entity_t;

typedef struct {
    char *data;
    size_t capacity;
    size_t length;
    bool overflow;
} ha_http_buffer_t;

static lv_obj_t *s_screen;
static ha_ui_header_t s_header;
static lv_obj_t *s_empty_label;
static lv_obj_t *s_portal_panel;
static lv_obj_t *s_portal_label;
static lv_obj_t *s_help_label;
static lv_obj_t *s_rows[HA_MAX_ENTITIES];
static lv_obj_t *s_names[HA_MAX_ENTITIES];
static lv_obj_t *s_states[HA_MAX_ENTITIES];
static lv_obj_t *s_units[HA_MAX_ENTITIES];
static lv_obj_t *s_accent_dots[HA_MAX_ENTITIES];
static lv_timer_t *s_ui_timer;
static lv_timer_t *s_power_timer;

static ha_entity_t s_entities[HA_MAX_ENTITIES];
static size_t s_entity_count;
static size_t s_selection;
static ha_status_t s_status;
static unsigned s_loaded_count;
static unsigned s_battery_tick;
static unsigned s_idle_seconds;
static bool s_dimmed, phone_focus;
static bool stay_awake, wake_guard;
static unsigned brightness=100;
static atomic_bool sleep_pending;
static RTC_NOINIT_ATTR volatile uint32_t phone_boot;
#define PHONE_BOOT_MAGIC 0x50484F4Eu
#define KEY_GPIO GPIO_NUM_0
static bool s_config_truncated;
static bool use_overview;
static lv_obj_t *dash_hint;
static unsigned confirm_ticks;
enum { OFF_IDLE, OFF_PENDING, OFF_ACCEPTED, OFF_REJECTED, OFF_EXPIRED, OFF_UNKNOWN,
       OFF_VERIFIED, OFF_REMAINING };
static atomic_int off_reply;
static unsigned off_ticks;
static int off_display;
static bool verify_off; // network task only
static bool off_busy(void) {
    int state=atomic_load(&off_reply);
    return state==OFF_PENDING || state==OFF_ACCEPTED;
}
static void off_tick(void);
static const char *const default_names[]={"Lights","Outside","Water","EV"};
static ha_config_t s_config;
static ha_ui_dashboard_layout_t s_layout;

static QueueHandle_t s_ui_queue;
static QueueHandle_t s_action_queue;
static EventGroupHandle_t s_network_events;
static SemaphoreHandle_t s_worker_stopped;
static TaskHandle_t s_worker_task;

static esp_netif_t *s_sta_netif;
static esp_netif_t *s_ap_netif;
static esp_event_handler_instance_t s_wifi_handler;
static esp_event_handler_instance_t s_ip_handler;
static bool s_wifi_initialized;
static bool s_wifi_started;
static bool s_wifi_handler_registered;
static bool s_ip_handler_registered;
static bool s_auth_ap_active;
static unsigned s_wifi_retries;
static char s_auth_ap_ssid[HA_AUTH_AP_SSID_SIZE];
static char s_auth_ap_password[HA_AUTH_AP_PASSWORD_SIZE];

static bool starts_with(const char *value, const char *prefix)
{
    return value && prefix && strncmp(value, prefix, strlen(prefix)) == 0;
}

static void copy_text(char *destination, size_t destination_size,
                      const char *source)
{
    if (!destination || destination_size == 0) return;
    if (!source) source = "";
    size_t length = strnlen(source, destination_size - 1);
    memmove(destination, source, length);
    destination[length] = '\0';
}

static bool is_ascii_label(const char *value)
{
    if (!value || value[0] == '\0') return false;
    for (const unsigned char *cursor = (const unsigned char *)value;
         *cursor; cursor++) {
        if (*cursor < 0x20 || *cursor > 0x7e) return false;
    }
    return true;
}

static bool configuration_valid(void)
{
    return !s_config_truncated && s_entity_count > 0 &&
           ha_config_validate(&s_config) == HA_CONFIG_OK;
}

static void load_entity_config(void)
{
    memset(s_entities, 0, sizeof(s_entities));
    s_entity_count = 0;
    s_config_truncated = false;
    confirm_ticks=0;
    use_overview=!strcmp(s_config.entity_ids[0],"sun.sun");
    for (size_t i=1;i<HA_MAX_ENTITIES;i++) if (s_config.entity_ids[i][0]) use_overview=false;
    if (use_overview) {
        s_entity_count=4;
        for (size_t i=0;i<4;i++) copy_text(s_entities[i].name,sizeof(s_entities[i].name),default_names[i]);
        return;
    }
    for (size_t i = 0; i < HA_MAX_ENTITIES; i++) {
        const char *configured_id = s_config.entity_ids[i];
        if (configured_id[0] == '\0') continue;
        ha_entity_t *entity = &s_entities[s_entity_count++];
        if (strlen(configured_id) >= sizeof(entity->id)) {
            s_config_truncated = true;
        }
        snprintf(entity->id, sizeof(entity->id), "%s", configured_id);
        const char *display_name = ha_entity_display_name(entity->id);
        copy_text(entity->name, sizeof(entity->name),
                  display_name ? display_name : entity->id);
        snprintf(entity->state, sizeof(entity->state), "Waiting");
        entity->kind = ha_entity_kind_from_id(entity->id);
    }
}

static void render_portal_instructions(bool visible)
{
    for (size_t i = 0; i < s_entity_count; i++) {
        if (!s_rows[i]) continue;
        if (visible) lv_obj_add_flag(s_rows[i], LV_OBJ_FLAG_HIDDEN);
        else lv_obj_remove_flag(s_rows[i], LV_OBJ_FLAG_HIDDEN);
    }
    if (s_help_label) {
        if (visible) lv_obj_add_flag(s_help_label, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_remove_flag(s_help_label, LV_OBJ_FLAG_HIDDEN);
    }
    if (!s_portal_panel || !s_portal_label) return;
    if (!visible) {
        lv_obj_add_flag(s_portal_panel, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    lv_label_set_text_fmt(s_portal_label,
                          "PORTAL LOGIN\n\nWi-Fi\n%s\n\nPassword\n%s\n\nOpen login page",
                          s_auth_ap_ssid, s_auth_ap_password);
    lv_obj_remove_flag(s_portal_panel, LV_OBJ_FLAG_HIDDEN);
}

static void render_status(void)
{
    if (confirm_ticks) {
        ha_ui_header_set_status(&s_header,"All lights off?",HA_UI_MAGENTA);
        return;
    }
    if (off_ticks && off_display!=OFF_IDLE && s_status!=HA_STATUS_PORTAL_REQUIRED) {
        static const char *const labels[]={"","Turning lights off...","Checking lights...",
            "HA rejected command","Not sent - retry","Result unknown",
            "HA reports 0 lights on","Lights still on"};
        ha_ui_header_set_status(&s_header,labels[off_display],
            off_display==OFF_VERIFIED ? HA_UI_CYAN : HA_UI_MAGENTA);
        return;
    }
    const char *text = "Setup required";
    uint32_t color = HA_UI_MAGENTA;
    bool show_portal = false;

    switch (s_status) {
    case HA_STATUS_WIFI_CONNECTING:
        text = "Connecting to Wi-Fi";
        color = HA_UI_VIOLET;
        break;
    case HA_STATUS_CHECKING_NETWORK:
        text = "Checking network access";
        color = HA_UI_VIOLET;
        break;
    case HA_STATUS_PORTAL_REQUIRED:
        text = "Portal login required";
        color = HA_UI_MAGENTA;
        show_portal = true;
        break;
    case HA_STATUS_PORTAL_AUTHORIZED:
        text = "Portal accepted  Checking HA";
        color = HA_UI_CYAN;
        break;
    case HA_STATUS_SYNCING:
        text = "Updating entity states";
        color = HA_UI_BLUE;
        break;
    case HA_STATUS_ONLINE:
        render_portal_instructions(false);
        if (use_overview) {
            ha_ui_header_set_status(&s_header,"OK details   Hold UP rooms",HA_UI_CYAN);
            return;
        }
        char online[32];
        snprintf(online, sizeof(online), "Online  %u/%u entities",
                 s_loaded_count, (unsigned)s_entity_count);
        ha_ui_header_set_status(&s_header, online, HA_UI_CYAN);
        return;
    case HA_STATUS_WIFI_OFFLINE:
        text = "Wi-Fi offline  Retrying";
        break;
    case HA_STATUS_AUTH_FAILED:
        text = "HA authentication failed";
        break;
    case HA_STATUS_LINK_WAIT:
    case HA_STATUS_LINK_LIVE:
    case HA_STATUS_LINK_ERROR:
        lv_label_set_text(dash_hint,s_selection==1 ? (stay_awake ? "Hold OK: battery mode" : "Hold OK: stay awake") : s_selection==3 ? "Hold OK: Wi-Fi" : !s_selection ? "Hold OK: all lights off" : phone_focus ? "OK grid   Hold UP rooms" : "OK zoom   Hold UP rooms");
        text=s_status==HA_STATUS_LINK_WAIT ? "Open Pocket Link" :
             s_status==HA_STATUS_LINK_LIVE ? "Bluetooth   Hold UP rooms" : "Bluetooth failed";
        break;
    case HA_STATUS_STALE:
        text = "No reply. Data may be old";
        break;
    case HA_STATUS_HA_UNAVAILABLE:
        text = "HA unavailable";
        break;
    case HA_STATUS_RESPONSE_TOO_LARGE:
        text = "Entity response is too large";
        break;
    case HA_STATUS_INVALID_RESPONSE:
        text = "Invalid Home Assistant response";
        break;
    case HA_STATUS_SENDING:
        text = "Sending command";
        color = HA_UI_VIOLET;
        break;
    case HA_STATUS_READ_ONLY:
        text = "Selected entity is read-only";
        color = HA_UI_BLUE;
        break;
    case HA_STATUS_CONFIG_REQUIRED:
    default:
        break;
    }

    render_portal_instructions(show_portal);
    ha_ui_header_set_status(&s_header, text, color);
}

static uint32_t entity_accent(size_t index)
{
    static const uint32_t accents[HA_MAX_ENTITIES] = {
        HA_UI_MAGENTA, HA_UI_CYAN, HA_UI_VIOLET, HA_UI_BLUE,
    };
    return accents[index % HA_MAX_ENTITIES];
}

static void render_row(size_t index)
{
    ha_entity_t *entity = &s_entities[index];
    bool selected = index == s_selection;
    uint32_t accent = entity_accent(index);
    ha_ui_card_set_selected(s_rows[index], selected, accent);
    if (s_accent_dots[index]) {
        uint32_t dot_color = selected ? HA_UI_TEXT : accent;
        lv_obj_set_style_bg_color(s_accent_dots[index],
                                  lv_color_hex(dot_color), 0);
    }
    lv_label_set_text(s_names[index], entity->name);
    lv_obj_set_style_text_color(s_names[index],
                                lv_color_hex(HA_UI_TEXT), 0);

    if (!entity->loaded || !entity->available) {
        lv_label_set_text(s_states[index], "--");
    } else {
        lv_label_set_text(s_states[index], entity->state);
    }
    lv_obj_set_style_text_color(s_states[index],
        lv_color_hex(!entity->available && entity->loaded ?
                     HA_UI_MAGENTA : HA_UI_TEXT), 0);

    lv_label_set_text(s_units[index],
                      entity->loaded && entity->available ? entity->unit : "");
    lv_obj_set_style_text_color(s_units[index],
                                lv_color_hex(HA_UI_TEXT), 0);
}

static void off_tick(void)
{
    int state=atomic_load(&off_reply);
    if (state!=off_display) {
        off_display=state;
        off_ticks=off_busy() ? 300 : 175;
        render_status();
    } else if (off_ticks && !--off_ticks) {
        int next=off_busy() ? OFF_UNKNOWN : OFF_IDLE;
        atomic_compare_exchange_strong(&off_reply,&state,next);
        off_display=atomic_load(&off_reply);
        off_ticks=off_display==OFF_IDLE ? 0 : 175;
        render_status();
    }
}

static void render_rows(void)
{
    for (size_t i = 0; i < s_entity_count; i++) render_row(i);
}

static void apply_entity_update(const ha_entity_update_t *update)
{
    if (!update || update->index >= s_entity_count) return;
    ha_entity_t *entity = &s_entities[update->index];
    bool was_loaded = entity->loaded;
    entity->loaded = true;
    entity->available = update->available;
    if (update->name[0] != '\0') {
        snprintf(entity->name, sizeof(entity->name), "%s", update->name);
    }
    snprintf(entity->state, sizeof(entity->state), "%s", update->state);
    snprintf(entity->unit, sizeof(entity->unit), "%s", update->unit);
    if (!was_loaded) s_loaded_count++;
    render_row(update->index);
    if (s_status == HA_STATUS_ONLINE) render_status();
}

static void refresh_battery(void)
{
    int soc = bsp_battery_soc();
    ha_ui_header_set_battery(&s_header, soc);
}

// Runs in the LVGL task. Worker results cross the queue as owned value copies;
// the networking task never retains or touches an LVGL object.
static void room_tick(void);
static void close_phone_rooms(void);
static void ui_tick(lv_timer_t *timer)
{
    (void)timer;
    ha_ui_event_t event;
    while (s_ui_queue && xQueueReceive(s_ui_queue, &event, 0) == pdTRUE) {
        if (event.kind == HA_UI_EVENT_STATUS) {
            s_status = event.data.status;
            if (s_status==HA_STATUS_LINK_WAIT || s_status==HA_STATUS_LINK_ERROR) close_phone_rooms();
            render_status();
        } else if (event.kind == HA_UI_EVENT_ENTITY) {
            apply_entity_update(&event.data.entity);
        }
    }

    if (confirm_ticks && !--confirm_ticks) {
        lv_label_set_text(dash_hint,"Hold OK: all lights off");
        render_status();
    }
    off_tick();
    room_tick();
    s_battery_tick++;
    if (s_battery_tick >= 125) {
        s_battery_tick = 0;
        refresh_battery();
        static unsigned reports;
        if (reports<8) {
            lv_mem_monitor_t mem;
            lv_mem_monitor(&mem);
            ESP_LOGI(TAG,"Display tick free=%u largest=%u",(unsigned)mem.free_size,(unsigned)mem.free_biggest_size);
            reports++;
        }
    }
}

// All three keys pull the same externally biased ADC node low. UP is
// the strongest pull-down. Do not allocate another ADC unit for wake.
static void sleep_worker(void *unused)
{
    vTaskDelay(pdMS_TO_TICKS(100));
    if (atomic_load(&sleep_pending) && !usb_serial_jtag_is_connected() &&
        bsp_button_read_mv()>1900 && gpio_input_enable(KEY_GPIO)==ESP_OK &&
        esp_deep_sleep_enable_gpio_wakeup(1ULL<<KEY_GPIO,ESP_GPIO_WAKEUP_GPIO_LOW)==ESP_OK) {
        if (atomic_load(&sleep_pending) && !usb_serial_jtag_is_connected()) {
            esp_deep_sleep_start();
        }
        esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);
    }
    atomic_store(&sleep_pending,false);
    vTaskDelete(NULL);
}

static void power_tick(lv_timer_t *timer)
{
    (void)timer;
    bool host=usb_serial_jtag_is_connected();
    if (wake_guard && bsp_button_read_mv()>1900) wake_guard=false;
    unsigned before=s_idle_seconds;
    s_idle_seconds=power_idle_next(before,host,stay_awake);
    unsigned level=power_brightness(s_idle_seconds,CONFIG_HA_DIM_AFTER_SECONDS,CONFIG_HA_DIM_BRIGHTNESS);
    if (level!=brightness) {
        bsp_display_backlight(level);
        brightness=level;
        s_dimmed=level<100;
    }
    static unsigned reports;
    if (++reports==2 || reports==33 || (level==0 && before==119))
        ESP_LOGI(TAG,"Power usb=%d level=%u idle=%u",host,level,s_idle_seconds);
    if (s_idle_seconds<POWER_SLEEP_SEC || off_busy() || wake_guard ||
        atomic_load(&sleep_pending)) return;
    phone_boot=(s_status==HA_STATUS_LINK_WAIT || s_status==HA_STATUS_LINK_LIVE ||
                s_status==HA_STATUS_LINK_ERROR) ? PHONE_BOOT_MAGIC : 0;
    atomic_store(&sleep_pending,true);
    if (xTaskCreate(sleep_worker,"ha_sleep",3072,NULL,4,NULL)!=pdPASS)
        atomic_store(&sleep_pending,false);
}

static void post_status(ha_status_t status)
{
    if (!s_ui_queue) return;
    ha_ui_event_t event = {
        .kind = HA_UI_EVENT_STATUS,
        .data.status = status,
    };
    xQueueSend(s_ui_queue, &event, 0);
}

static void post_entity(size_t index, const char *name, const char *state,
                        const char *unit, bool available)
{
    if (!s_ui_queue) return;
    ha_ui_event_t event = {
        .kind = HA_UI_EVENT_ENTITY,
        .data.entity.index = index,
        .data.entity.available = available,
    };
    snprintf(event.data.entity.name, sizeof(event.data.entity.name), "%s",
             name ? name : "");
    snprintf(event.data.entity.state, sizeof(event.data.entity.state), "%s",
             state ? state : "Unknown");
    snprintf(event.data.entity.unit, sizeof(event.data.entity.unit), "%s",
             unit ? unit : "");
    xQueueSend(s_ui_queue, &event, 0);
}

static esp_err_t http_event(esp_http_client_event_t *event)
{
    ha_http_buffer_t *buffer = event->user_data;
    if (event->event_id != HTTP_EVENT_ON_DATA || !buffer || !buffer->data ||
        buffer->capacity == 0 || event->data_len <= 0) {
        return ESP_OK;
    }
    if (buffer->length + (size_t)event->data_len >= buffer->capacity) {
        buffer->overflow = true;
        return ESP_OK;
    }
    memcpy(buffer->data + buffer->length, event->data, event->data_len);
    buffer->length += event->data_len;
    buffer->data[buffer->length] = '\0';
    return ESP_OK;
}

// Performs one bounded request. The token is used only as an HTTP header and
// is deliberately excluded from logs and error strings.
static esp_err_t http_request_internal(const char *url,
                                       esp_http_client_method_t method,
                                       const char *body, char *response,
                                       size_t response_size, int *status_code,
                                       bool authorize)
{
    ha_http_buffer_t buffer = {
        .data = response,
        .capacity = response_size,
    };
    if (response && response_size > 0) response[0] = '\0';

    esp_http_client_config_t config = {
        .url = url,
        .event_handler = http_event,
        .user_data = &buffer,
        .timeout_ms = 4000,
        .keep_alive_enable = true,
        .disable_auto_redirect = true,
    };
    if (starts_with(url, "https://")) config.crt_bundle_attach = esp_crt_bundle_attach;

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) return ESP_ERR_NO_MEM;

    char authorization[400] = { 0 };
    if (authorize) {
        int auth_length = snprintf(authorization, sizeof(authorization),
                                   "Bearer %s", s_config.access_token);
        if (auth_length <= 0 ||
            (size_t)auth_length >= sizeof(authorization)) {
            esp_http_client_cleanup(client);
            return ESP_ERR_INVALID_SIZE;
        }
        esp_http_client_set_header(client, "Authorization", authorization);
    }

    esp_http_client_set_header(client, "Accept", "application/json");
    esp_http_client_set_method(client, method);
    if (body) {
        esp_http_client_set_header(client, "Content-Type", "application/json");
        esp_http_client_set_post_field(client, body, strlen(body));
    }

    esp_err_t error = esp_http_client_perform(client);
    if (status_code) *status_code = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    memset(authorization, 0, sizeof(authorization));
    if (buffer.overflow) return ESP_ERR_INVALID_SIZE;
    return error;
}

static esp_err_t http_request(const char *url, esp_http_client_method_t method,
                              const char *body, char *response,
                              size_t response_size, int *status_code)
{
    return http_request_internal(url, method, body, response, response_size,
                                 status_code, true);
}

static bool build_ha_probe_url(char *url, size_t url_size)
{
    if (!url || url_size == 0) return false;
    size_t base_length = strlen(s_config.base_url);
    const char *separator = base_length > 0 &&
        s_config.base_url[base_length - 1] == '/' ? "" : "/";
    int written = snprintf(url, url_size, "%s%sapi/", s_config.base_url,
                           separator);
    return written > 0 && (size_t)written < url_size;
}

static bool response_has_ha_message(const char *response)
{
    cJSON *root = cJSON_Parse(response ? response : "");
    if (!root) return false;
    cJSON *message = cJSON_GetObjectItemCaseSensitive(root, "message");
    bool valid = cJSON_IsString(message) && message->valuestring &&
                 message->valuestring[0] != '\0';
    cJSON_Delete(root);
    return valid;
}

// HA can answer /api/ with a plain-text 401. Check a public, HA-specific
// endpoint first on HTTP instead of treating any 401 as proof of identity.
static bool provider_metadata_matches(const char *response)
{
    cJSON *root = cJSON_Parse(response ? response : "");
    if (!root) return false;
    const cJSON *providers = cJSON_IsArray(root) ? root :
        cJSON_GetObjectItemCaseSensitive(root, "providers");
    bool found = false;
    if (cJSON_IsArray(providers)) {
        const cJSON *provider;
        cJSON_ArrayForEach(provider, providers) {
            const char *type = cJSON_GetStringValue(
                cJSON_GetObjectItemCaseSensitive(provider, "type"));
            if (type && !strcmp(type, "homeassistant")) {
                found = true;
                break;
            }
        }
    }
    cJSON_Delete(root);
    return found;
}

// This preflight never carries the Home Assistant token. HTTPS responses are
// accepted only after certificate validation; HTTP responses must look like a
// Home Assistant JSON API response before an authenticated request is allowed.
static bool ha_endpoint_reached(char *response)
{
    char url[HA_URL_SIZE];
    if (!build_ha_probe_url(url, sizeof(url))) return false;

    if (starts_with(url, "http://")) {
        char public_url[HA_URL_SIZE];
        int code = 0;
        size_t length = strlen(s_config.base_url);
        while (length && s_config.base_url[length-1] == '/') length--;
        int n = snprintf(public_url, sizeof(public_url), "%.*s/auth/providers",
                         (int)length, s_config.base_url);
        if (n <= 0 || n >= (int)sizeof(public_url)) return false;
        esp_err_t probe = http_request_internal(public_url, HTTP_METHOD_GET, NULL,
                                                 response, HA_RESPONSE_SIZE, &code, false);
        if (probe == ESP_OK && code == 200 && provider_metadata_matches(response))
            return true;
        if (xEventGroupGetBits(s_network_events) & HA_STOP_BIT) return false;
    }

    int status_code = 0;
    esp_err_t error = http_request_internal(
        url, HTTP_METHOD_GET, NULL, response, HA_PROBE_RESPONSE_SIZE,
        &status_code, false);
    bool endpoint_status = status_code == 200 || status_code == 401 ||
                           status_code == 403;
    if (!endpoint_status) {
        ESP_LOGW(TAG, "HA preflight rejected: status=%d error=%s",
                 status_code, esp_err_to_name(error));
        return false;
    }

    // ESP HTTP Client reports an authentication error for some valid 401/403
    // responses that omit WWW-Authenticate. Receiving that status over a
    // certificate-validated HTTPS connection still proves the endpoint was
    // reached, so do not mistake it for a transport failure. A successful 200
    // response must still have completed normally.
    if (status_code == 200 && error != ESP_OK) {
        ESP_LOGW(TAG, "HA preflight incomplete: status=%d error=%s",
                 status_code, esp_err_to_name(error));
        return false;
    }
    return starts_with(url, "https://") || response_has_ha_message(response);
}

static ha_captive_probe_result_t captive_portal_probe(char *response)
{
    int status_code = 0;
    esp_err_t error = http_request_internal(
        CONFIG_HA_CAPTIVE_CHECK_URL, HTTP_METHOD_GET, NULL, response,
        HA_PROBE_RESPONSE_SIZE, &status_code, false);
    bool completed = error == ESP_OK || error == ESP_ERR_INVALID_SIZE;
    return ha_captive_probe_classify(completed, status_code);
}

static bool parse_entity_response(size_t index, const char *json)
{
    cJSON *root = cJSON_Parse(json);
    if (!root) return false;

    cJSON *state = cJSON_GetObjectItemCaseSensitive(root, "state");
    cJSON *attributes = cJSON_GetObjectItemCaseSensitive(root, "attributes");
    cJSON *friendly_name = attributes ?
        cJSON_GetObjectItemCaseSensitive(attributes, "friendly_name") : NULL;
    cJSON *unit = attributes ?
        cJSON_GetObjectItemCaseSensitive(attributes, "unit_of_measurement") : NULL;

    bool valid = cJSON_IsString(state) && state->valuestring;
    if (valid) {
        const char *name = ha_entity_display_name(s_entities[index].id);
        if (!name && cJSON_IsString(friendly_name) &&
            is_ascii_label(friendly_name->valuestring)) {
            name = friendly_name->valuestring;
        }
        if (!name) name = s_entities[index].id;
        const char *unit_text = cJSON_IsString(unit) ? unit->valuestring : "";
        bool available = strcmp(state->valuestring, "unavailable") != 0 &&
                         strcmp(state->valuestring, "unknown") != 0;
        post_entity(index, name, state->valuestring, unit_text, available);
    }
    cJSON_Delete(root);
    return valid;
}

static bool fetch_entity(size_t index, char *response)
{
    char url[HA_URL_SIZE];
    if (!ha_build_state_url(s_config.base_url, s_entities[index].id,
                            url, sizeof(url))) {
        post_status(HA_STATUS_CONFIG_REQUIRED);
        return false;
    }

    int status_code = 0;
    esp_err_t error = http_request(url, HTTP_METHOD_GET, NULL, response,
                                   HA_RESPONSE_SIZE, &status_code);
    if (error == ESP_ERR_INVALID_SIZE) {
        post_status(HA_STATUS_RESPONSE_TOO_LARGE);
        post_entity(index, s_entities[index].id, "Response too large", "", false);
        return false;
    }
    if (status_code == 401 || status_code == 403) {
        post_status(HA_STATUS_AUTH_FAILED);
        post_entity(index, s_entities[index].id, "Auth failed", "", false);
        return false;
    }
    if (error != ESP_OK) {
        post_status(HA_STATUS_HA_UNAVAILABLE);
        return false;
    }
    if (status_code == 404) {
        post_entity(index, s_entities[index].id, "Not found", "", false);
        return false;
    }
    if (status_code != 200 || !parse_entity_response(index, response)) {
        post_status(HA_STATUS_INVALID_RESPONSE);
        post_entity(index, s_entities[index].id, "Invalid response", "", false);
        return false;
    }
    return true;
}

static unsigned parse_overview(char *response, bool phone);
static unsigned sync_overview(char *response)
{
    char url[HA_URL_SIZE];
    int code=0;
    if (!build_ha_probe_url(url,sizeof(url))) return 0;
    strcat(url,"template");
    esp_err_t err=http_request(url,HTTP_METHOD_POST,overview_body,response,HA_RESPONSE_SIZE,&code);
    // This template only reads state. Never replay a control request.
    if ((err!=ESP_OK && err!=ESP_ERR_INVALID_SIZE && code<=200) || code==408 || code>=500) {
        vTaskDelay(pdMS_TO_TICKS(250));
        EventBits_t bits=xEventGroupGetBits(s_network_events);
        if ((bits & (HA_STOP_BIT|HA_RECHECK_BIT)) || !(bits & HA_WIFI_CONNECTED_BIT)) return 0;
        if (!uxQueueMessagesWaiting(s_action_queue)) {
            code=0;
            err=http_request(url,HTTP_METHOD_POST,overview_body,response,HA_RESPONSE_SIZE,&code);
        }
    }
    if (err==ESP_OK && code==200 && strncmp(response,"PC2:",4)) {
        post_status(HA_STATUS_INVALID_RESPONSE);
        return 0;
    }
    if (err!=ESP_OK || code!=200) {
        ESP_LOGW(TAG,"Overview HTTP=%d unavailable",code);
        post_status(code==401 || code==403 ? HA_STATUS_AUTH_FAILED :
                    err==ESP_ERR_INVALID_SIZE ? HA_STATUS_RESPONSE_TOO_LARGE :
                    code<=0 ? HA_STATUS_STALE : HA_STATUS_HA_UNAVAILABLE);
        return 0;
    }
    return parse_overview(response,false);
}

static unsigned parse_overview(char *response, bool phone)
{
    cJSON *root=cJSON_Parse(response+4);
    if (!cJSON_IsArray(root) || cJSON_GetArraySize(root)!=4) {
        cJSON_Delete(root);
        post_status(HA_STATUS_INVALID_RESPONSE);
        return 0;
    }
    unsigned mask=0;
    for (unsigned i=0;i<4;i++) {
        cJSON *card=cJSON_GetArrayItem(root,i);
        const char *label=cJSON_GetStringValue(cJSON_GetArrayItem(card,0));
        const char *value=cJSON_GetStringValue(cJSON_GetArrayItem(card,1));
        const char *unit=cJSON_GetStringValue(cJSON_GetArrayItem(card,2));
        if (!label || !value || !unit) continue;
        if (value[0] && !strcmp(label,default_names[i])) mask|=1u<<i;
        if (verify_off && i==0 && !strcmp(label,"Lights") && value[0]) {
            int expected=OFF_ACCEPTED;
            atomic_compare_exchange_strong(&off_reply,&expected,!strcmp(value,"0") ? OFF_VERIFIED : OFF_REMAINING);
            verify_off=false;
        }
        if (!strcmp(value,"Disconnected") || !strcmp(value,"disconnected")) { value="Not"; unit="connected"; }
        if (!strcmp(value,"Connected") || !strcmp(value,"connected")) value="Plugged";
        if (!strcmp(unit,"\xC2\xB0" "F")) unit="deg F";
        if (!strcmp(unit,"\xC2\xB0" "C")) unit="deg C";
        post_entity(i,label,value,unit,value[0]!=0);
    }
    cJSON_Delete(root);
    ESP_LOGI(TAG,"Overview primary mask=%u",mask);
    post_status(phone ? HA_STATUS_LINK_LIVE : HA_STATUS_ONLINE);
    return 4;
}

static void all_lights_off(void)
{
    char url[HA_URL_SIZE];
    int code=0;
    if (!build_ha_probe_url(url,sizeof(url))) { atomic_store(&off_reply,OFF_EXPIRED); return; }
    strcat(url,"services/light/turn_off");
    esp_err_t err=http_request(url,HTTP_METHOD_POST,"{\"entity_id\":\"all\"}",NULL,0,&code);
    ESP_LOGI(TAG,"All-off HTTP=%d completed=%d",code,err==ESP_OK);
    verify_off=err==ESP_OK && code>=200 && code<300;
    atomic_store(&off_reply,verify_off ? OFF_ACCEPTED :
        (code>=400 && code<500 ? OFF_REJECTED : OFF_UNKNOWN));
}

static unsigned sync_entities(char *response)
{
    if (use_overview) return sync_overview(response);
    unsigned successes = 0;
    post_status(HA_STATUS_SYNCING);
    for (size_t i = 0; i < s_entity_count; i++) {
        EventBits_t bits = xEventGroupGetBits(s_network_events);
        if (bits & HA_STOP_BIT || !(bits & HA_WIFI_CONNECTED_BIT)) break;
        if (uxQueueMessagesWaiting(s_action_queue)) break;
        if (fetch_entity(i, response)) successes++;
    }
    if (successes > 0) {
        ESP_LOGI(TAG, "HA state sync succeeded");
        post_status(HA_STATUS_ONLINE);
    }
    return successes;
}

static void toggle_entity(size_t index, char *response)
{
    if (index >= s_entity_count || !ha_entity_can_toggle(s_entities[index].kind)) {
        post_status(HA_STATUS_READ_ONLY);
        return;
    }

    char url[HA_URL_SIZE];
    if (!ha_build_service_url(s_config.base_url, s_entities[index].kind,
                              url, sizeof(url))) {
        post_status(HA_STATUS_CONFIG_REQUIRED);
        return;
    }
    char body[96];
    int written = snprintf(body, sizeof(body), "{\"entity_id\":\"%s\"}",
                           s_entities[index].id);
    if (written <= 0 || (size_t)written >= sizeof(body)) {
        post_status(HA_STATUS_CONFIG_REQUIRED);
        return;
    }

    post_status(HA_STATUS_SENDING);
    int status_code = 0;
    // A service call can report every state changed while it ran. Discard that
    // unbounded response and fetch only the selected entity immediately after.
    esp_err_t error = http_request(url, HTTP_METHOD_POST, body, NULL, 0,
                                   &status_code);
    if (error != ESP_OK) {
        post_status(HA_STATUS_HA_UNAVAILABLE);
    } else if (status_code == 401 || status_code == 403) {
        post_status(HA_STATUS_AUTH_FAILED);
    } else if (status_code < 200 || status_code >= 300) {
        post_status(HA_STATUS_HA_UNAVAILABLE);
    } else {
        fetch_entity(index, response);
        post_status(HA_STATUS_ONLINE);
    }
}

static void wifi_event(void *argument, esp_event_base_t base, int32_t id,
                       void *data)
{
    (void)argument;
    (void)base;
    (void)data;
    if (!s_network_events) return;

    if (id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupSetBits(s_network_events, HA_RECHECK_BIT);
        xEventGroupClearBits(s_network_events, HA_WIFI_CONNECTED_BIT);
        if (xEventGroupGetBits(s_network_events) & HA_STOP_BIT) return;
        if (s_wifi_retries < 5) {
            s_wifi_retries++;
            esp_wifi_connect();
        } else {
            xEventGroupSetBits(s_network_events, HA_WIFI_FAILED_BIT);
        }
    }
}

static void ip_event(void *argument, esp_event_base_t base, int32_t id,
                     void *data)
{
    (void)argument;
    (void)base;
    (void)data;
    if (id != IP_EVENT_STA_GOT_IP || !s_network_events) return;
    s_wifi_retries = 0;
    xEventGroupClearBits(s_network_events, HA_WIFI_FAILED_BIT);
    xEventGroupSetBits(s_network_events, HA_WIFI_CONNECTED_BIT);
}

static esp_err_t auth_ap_configure_dns(void)
{
    esp_netif_dns_info_t dns = { 0 };
    esp_err_t error = esp_netif_get_dns_info(s_sta_netif, ESP_NETIF_DNS_MAIN,
                                             &dns);
    if (error != ESP_OK) return error;

    error = esp_netif_dhcps_stop(s_ap_netif);
    if (error != ESP_OK &&
        error != ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED) {
        return error;
    }
    uint8_t offer_dns = DHCPS_OFFER_DNS;
    error = esp_netif_dhcps_option(s_ap_netif, ESP_NETIF_OP_SET,
                                   ESP_NETIF_DOMAIN_NAME_SERVER,
                                   &offer_dns, sizeof(offer_dns));
    if (error == ESP_OK) {
        error = esp_netif_set_dns_info(s_ap_netif, ESP_NETIF_DNS_MAIN, &dns);
    }
    esp_err_t start_error = esp_netif_dhcps_start(s_ap_netif);
    if (start_error == ESP_ERR_ESP_NETIF_DHCP_ALREADY_STARTED) {
        start_error = ESP_OK;
    }
    return error == ESP_OK ? start_error : error;
}

static void auth_ap_generate_credentials(void)
{
    uint8_t mac[6] = { 0 };
    if (esp_wifi_get_mac(WIFI_IF_STA, mac) != ESP_OK) {
        esp_fill_random(mac, sizeof(mac));
    }
    snprintf(s_auth_ap_ssid, sizeof(s_auth_ap_ssid), "FoloHA-Auth-%02X%02X",
             mac[4], mac[5]);
    snprintf(s_auth_ap_password, sizeof(s_auth_ap_password), "%08lX",
             (unsigned long)esp_random());
    memset(mac, 0, sizeof(mac));
}

// Starts a one-client WPA2 SoftAP and routes it through the already-connected
// station. The upstream captive portal therefore observes the AI Passport's
// station MAC/IP, not the browser's original Wi-Fi identity.
static esp_err_t auth_ap_start(void)
{
    if (s_auth_ap_active) return ESP_OK;
    if (!s_sta_netif || !s_ap_netif) return ESP_ERR_INVALID_STATE;
    auth_ap_generate_credentials();

    wifi_config_t access_point = { 0 };
    size_t ssid_length = strlen(s_auth_ap_ssid);
    memcpy(access_point.ap.ssid, s_auth_ap_ssid, ssid_length);
    access_point.ap.ssid_len = ssid_length;
    memcpy(access_point.ap.password, s_auth_ap_password,
           strlen(s_auth_ap_password));
    access_point.ap.channel = 1;
    access_point.ap.max_connection = HA_AUTH_AP_MAX_CLIENTS;
    access_point.ap.authmode = WIFI_AUTH_WPA2_PSK;
    access_point.ap.pmf_cfg.required = false;

    esp_err_t error = esp_wifi_set_mode(WIFI_MODE_APSTA);
    if (error == ESP_OK) {
        error = esp_wifi_set_config(WIFI_IF_AP, &access_point);
    }
    if (error == ESP_OK) error = esp_wifi_set_ps(WIFI_PS_NONE);
    if (error == ESP_OK) error = auth_ap_configure_dns();
    if (error == ESP_OK) error = esp_netif_set_default_netif(s_sta_netif);
    if (error == ESP_OK) error = esp_netif_napt_enable(s_ap_netif);
    memset(&access_point, 0, sizeof(access_point));

    if (error != ESP_OK) {
        esp_netif_napt_disable(s_ap_netif);
        esp_wifi_set_mode(WIFI_MODE_STA);
        esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
        memset(s_auth_ap_password, 0, sizeof(s_auth_ap_password));
        return error;
    }
    s_auth_ap_active = true;
    ESP_LOGI(TAG, "captive portal authentication bridge started: %s",
             s_auth_ap_ssid);
    return ESP_OK;
}

static void auth_ap_stop(void)
{
    if (!s_auth_ap_active) return;
    esp_netif_napt_disable(s_ap_netif);
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
    s_auth_ap_active = false;
    memset(s_auth_ap_password, 0, sizeof(s_auth_ap_password));
    ESP_LOGI(TAG, "captive portal authentication bridge stopped");
}

static esp_err_t wifi_start(void)
{
    esp_err_t error = demo_radio_nvs_prepare();
    if (error != ESP_OK) return error;
    error = demo_radio_network_prepare();
    if (error != ESP_OK) return error;

    s_sta_netif = esp_netif_create_default_wifi_sta();
    if (!s_sta_netif) return ESP_ERR_NO_MEM;
    s_ap_netif = esp_netif_create_default_wifi_ap();
    if (!s_ap_netif) return ESP_ERR_NO_MEM;

    wifi_init_config_t init_config = WIFI_INIT_CONFIG_DEFAULT();
    error = esp_wifi_init(&init_config);
    if (error != ESP_OK) return error;
    s_wifi_initialized = true;

    error = esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                wifi_event, NULL, &s_wifi_handler);
    if (error != ESP_OK) return error;
    s_wifi_handler_registered = true;
    error = esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                ip_event, NULL, &s_ip_handler);
    if (error != ESP_OK) return error;
    s_ip_handler_registered = true;

    wifi_config_t station = { 0 };
    memcpy(station.sta.ssid, s_config.wifi_ssid, strlen(s_config.wifi_ssid));
    memcpy(station.sta.password, s_config.wifi_password,
           strlen(s_config.wifi_password));
    station.sta.threshold.authmode = WIFI_AUTH_OPEN;
    station.sta.pmf_cfg.capable = true;
    station.sta.pmf_cfg.required = false;

    error = esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (error == ESP_OK) error = esp_wifi_set_mode(WIFI_MODE_STA);
    if (error == ESP_OK) error = esp_wifi_set_config(WIFI_IF_STA, &station);
    if (error == ESP_OK) error = esp_wifi_set_ps(WIFI_PS_NONE);
    if (error == ESP_OK) error = esp_wifi_start();
    if (error == ESP_OK) s_wifi_started = true;
    memset(&station, 0, sizeof(station));
    return error;
}

static void wifi_stop(void)
{
    auth_ap_stop();
    if (s_wifi_started) {
        esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
        esp_wifi_disconnect();
        esp_wifi_stop();
        s_wifi_started = false;
    }
    if (s_ip_handler_registered) {
        esp_event_handler_instance_unregister(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                              s_ip_handler);
        s_ip_handler_registered = false;
    }
    if (s_wifi_handler_registered) {
        esp_event_handler_instance_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                              s_wifi_handler);
        s_wifi_handler_registered = false;
    }
    if (s_wifi_initialized) {
        esp_wifi_deinit();
        s_wifi_initialized = false;
    }
    if (s_sta_netif) {
        esp_netif_destroy_default_wifi(s_sta_netif);
        s_sta_netif = NULL;
    }
    if (s_ap_netif) {
        esp_netif_destroy_default_wifi(s_ap_netif);
        s_ap_netif = NULL;
    }
}

static bool wait_for_portal_authorization(char *response)
{
    if (auth_ap_start() != ESP_OK) {
        post_status(HA_STATUS_WIFI_OFFLINE);
        return false;
    }
    post_status(HA_STATUS_PORTAL_REQUIRED);

    while (true) {
        EventBits_t bits = xEventGroupGetBits(s_network_events);
        if (bits & HA_STOP_BIT || !(bits & HA_WIFI_CONNECTED_BIT)) break;

        ha_captive_probe_result_t probe = captive_portal_probe(response);
        if (probe == HA_CAPTIVE_PROBE_OPEN) {
            post_status(HA_STATUS_PORTAL_AUTHORIZED);
            auth_ap_stop();
            return true;
        }

        TickType_t deadline = xTaskGetTickCount() +
            pdMS_TO_TICKS(HA_CAPTIVE_RECHECK_MS);
        while (xTaskGetTickCount() < deadline) {
            bits = xEventGroupGetBits(s_network_events);
            if (bits & HA_STOP_BIT || !(bits & HA_WIFI_CONNECTED_BIT)) break;
            vTaskDelay(pdMS_TO_TICKS(250));
        }
    }

    auth_ap_stop();
    return false;
}

static void wait_for_network_retry(void)
{
    TickType_t deadline = xTaskGetTickCount() +
        pdMS_TO_TICKS(CONFIG_HA_POLL_SECONDS * 1000);
    while (xTaskGetTickCount() < deadline) {
        EventBits_t bits = xEventGroupGetBits(s_network_events);
        if (bits & HA_STOP_BIT || !(bits & HA_WIFI_CONNECTED_BIT)) return;
        // Wake on user input, leaving the request queued until the gate succeeds.
        ha_action_t action;
        if (xQueuePeek(s_action_queue, &action, pdMS_TO_TICKS(250)) == pdTRUE) {
            vTaskDelay(pdMS_TO_TICKS(200));
            return;
        }
    }
}

// Owns Wi-Fi, HTTP and JSON work. Requests are bounded to four seconds and the
// task checks the stop bit between every entity so teardown has a known bound.
#include "pocket_rooms.inc"
bool home_assistant_pin_private(void) { return !s_screen; }

static void close_phone_rooms(void)
{
    confirm_ticks=0;
    off_ticks=0;
    view=FAVORITES;
    if (overlay) lv_obj_add_flag(overlay,LV_OBJ_FLAG_HIDDEN);
}
#include "phone_dashboard.inc"
// Switch modes without waiting for an HTTP request to finish.
static void phone_restart(void *unused)
{
    vTaskDelay(pdMS_TO_TICKS(450));
    phone_boot=PHONE_BOOT_MAGIC;
    esp_restart();
}
static void request_phone(void)
{
    if (xTaskCreate(phone_restart,"phone_boot",2048,NULL,5,NULL)==pdPASS) {
        ESP_LOGI(TAG,"Phone link requested");
        lv_label_set_text(dash_hint,"Starting Bluetooth...");
    } else lv_label_set_text(dash_hint,"Busy - try again");
}

static void network_task(void *argument)
{
    (void)argument;
    bool joined=false;
    bool validated = false;
    unsigned warmups = 0;
    char *response = malloc(HA_RESPONSE_SIZE);
    if (!response) {
        post_status(HA_STATUS_HA_UNAVAILABLE);
        goto done;
    }

    bool force_phone=(esp_reset_reason()==ESP_RST_SW || esp_reset_reason()==ESP_RST_DEEPSLEEP)
                     && phone_boot==PHONE_BOOT_MAGIC;
    phone_boot=0;
    if (use_overview && force_phone) {
        phone_dashboard(response);
        goto done;
    }
    if (wifi_start() != ESP_OK) {
        post_status(HA_STATUS_WIFI_OFFLINE);
        goto done;
    }

    while (!(xEventGroupGetBits(s_network_events) & HA_STOP_BIT)) {
        if (!validated) post_status(HA_STATUS_WIFI_CONNECTING);
        EventBits_t bits = xEventGroupWaitBits(
            s_network_events,
            HA_WIFI_CONNECTED_BIT | HA_WIFI_FAILED_BIT | HA_STOP_BIT,
            pdFALSE, pdFALSE, pdMS_TO_TICKS(15000));
        if (bits & HA_STOP_BIT) break;
        if (!(bits & HA_WIFI_CONNECTED_BIT)) {
            if (use_overview && !joined && !(xEventGroupGetBits(s_network_events)&HA_WIFI_CONNECTED_BIT)) {
                wifi_stop();
                phone_dashboard(response);
                goto done;
            }
            post_status(HA_STATUS_WIFI_OFFLINE);
            vTaskDelay(pdMS_TO_TICKS(5000));
            s_wifi_retries = 0;
            xEventGroupClearBits(s_network_events, HA_WIFI_FAILED_BIT);
            esp_wifi_connect();
            continue;
        }

        joined=true;
        if (xEventGroupClearBits(s_network_events, HA_RECHECK_BIT) & HA_RECHECK_BIT)
            validated = false;
        if (!validated) {
            post_status(HA_STATUS_CHECKING_NETWORK);
            bool ha_reached = ha_endpoint_reached(response);
            ha_captive_probe_result_t captive_probe =
                ha_reached ? HA_CAPTIVE_PROBE_UNAVAILABLE :
                             captive_portal_probe(response);
            ha_network_gate_result_t gate =
                ha_network_gate_decide(ha_reached, captive_probe);
            if (gate == HA_NETWORK_GATE_PORTAL) {
                if (wait_for_portal_authorization(response)) continue;
                if (xEventGroupGetBits(s_network_events) & HA_STOP_BIT) break;
                post_status(HA_STATUS_WIFI_OFFLINE);
                continue;
            }
            if (gate == HA_NETWORK_GATE_HA_UNAVAILABLE) {
                post_status(HA_STATUS_HA_UNAVAILABLE);
                wait_for_network_retry();
                continue;
            }
            if (gate == HA_NETWORK_GATE_OFFLINE) {
                post_status(HA_STATUS_WIFI_OFFLINE);
                wait_for_network_retry();
                continue;
            }

        validated = true;
        }
        if (xEventGroupGetBits(s_network_events) & (HA_RECHECK_BIT|HA_STOP_BIT)) continue;
        // Warm the heat pump page and check a second read after normal polling.
        static const unsigned checks[]={DASH_CLIMATE,0,DASH_CLIMATE};
        unsigned synced = sync_entities(response);
        if (synced && warmups < sizeof(checks)/sizeof(checks[0]) && !uxQueueMessagesWaiting(s_action_queue)) {
            const ha_action_t probe={.kind=HA_ACTION_ROOM,.index=checks[warmups],.queued_at=xTaskGetTickCount()};
            if (xQueueSend(s_action_queue,&probe,0)==pdTRUE) warmups++;
        }
        TickType_t next_sync = xTaskGetTickCount() +
            pdMS_TO_TICKS(CONFIG_HA_POLL_SECONDS * 1000);
        while (xTaskGetTickCount() < next_sync) {
            bits = xEventGroupGetBits(s_network_events);
            if (bits & (HA_STOP_BIT|HA_RECHECK_BIT) || !(bits & HA_WIFI_CONNECTED_BIT)) break;
            ha_action_t action;
            if (xQueueReceive(s_action_queue, &action, pdMS_TO_TICKS(250)) == pdTRUE) {
                if (action.kind == HA_ACTION_REFRESH) break;
                bits=xEventGroupGetBits(s_network_events);
                if ((bits & (HA_STOP_BIT|HA_RECHECK_BIT)) || !(bits & HA_WIFI_CONNECTED_BIT)) {
                    if (action.kind==HA_ACTION_ALL_OFF) atomic_store(&off_reply,OFF_EXPIRED);
                    if (action.kind==HA_ACTION_ROOM && !action.target[0])
                        xQueueSendToFront(s_action_queue,&action,0);
                    break;
                }
                // A reconnect must never replay an old button command.
                bool control=action.kind==HA_ACTION_ALL_OFF || action.kind==HA_ACTION_TOGGLE || action.target[0];
                if (control && (xTaskGetTickCount()-action.queued_at>pdMS_TO_TICKS(2000))) {
                    if (action.kind==HA_ACTION_ALL_OFF) atomic_store(&off_reply,OFF_EXPIRED);
                    if (action.kind!=HA_ACTION_ROOM) break;
                    action.target[0]=0; // refresh only
                }
                if (action.kind==HA_ACTION_ALL_OFF) {
                    if (use_overview && atomic_load(&off_reply)==OFF_PENDING) all_lights_off();
                    vTaskDelay(pdMS_TO_TICKS(400));
                    break;
                }
                if (action.kind == HA_ACTION_ROOM) room_fetch(&action, response);
                else toggle_entity(action.index, response);
            }
        }
        if (!(xEventGroupGetBits(s_network_events) & HA_WIFI_CONNECTED_BIT)) {
            post_status(HA_STATUS_WIFI_OFFLINE);
        }
    }

done:
    wifi_stop();
    if (response) {
        memset(response, 0, HA_RESPONSE_SIZE);
        free(response);
    }
    s_worker_task = NULL;
    if (s_worker_stopped) xSemaphoreGive(s_worker_stopped);
    vTaskDelete(NULL);
}

static lv_obj_t *create_row(lv_obj_t *parent, size_t index)
{
    if (!parent || index >= HA_MAX_ENTITIES) return NULL;
    const ha_ui_rect_t *rect = &s_layout.tiles[index];
    lv_obj_t *row = ha_ui_card_create(parent, rect->x, rect->y,
                                      rect->width, rect->height);

    s_accent_dots[index] = ha_ui_accent_dot_create(
        row, 12, 14, entity_accent(index));

    lv_obj_t *name = lv_label_create(row);
    lv_obj_set_pos(name, 25, 8);
    lv_obj_set_size(name, rect->width - 34, 22);
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_color(name, lv_color_hex(HA_UI_TEXT), 0);
    lv_obj_set_style_text_font(name, &lv_font_ha_cn_16, 0);

    lv_obj_t *state = lv_label_create(row);
    lv_obj_set_pos(state, 8, 35);
    lv_obj_set_size(state, rect->width - 16, 28);
    lv_label_set_long_mode(state, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(state, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(state, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(state, lv_color_hex(HA_UI_TEXT), 0);

    lv_obj_t *unit = lv_label_create(row);
    lv_obj_set_pos(unit, 8, 67);
    lv_obj_set_size(unit, rect->width - 16, 18);
    lv_label_set_long_mode(unit, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(unit, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(unit, lv_color_hex(HA_UI_TEXT), 0);
    lv_obj_set_style_text_font(unit, &lv_font_ha_cn_16, 0);

    s_rows[index] = row;
    s_names[index] = name;
    s_states[index] = state;
    s_units[index] = unit;
    return row;
}

void home_assistant_app_start(const ha_config_t *config)
{
    memset(&s_config, 0, sizeof(s_config));
    if (config) memcpy(&s_config, config, sizeof(s_config));
    load_entity_config();
    stay_awake=false;
    brightness=100;
    wake_guard=esp_reset_reason()==ESP_RST_DEEPSLEEP;
    if (wake_guard) gpio_hold_dis(KEY_GPIO);
    s_selection = 0;
    phone_focus=false;
    s_loaded_count = 0;
    s_battery_tick = 0;
    s_idle_seconds = 0;
    s_dimmed = false;
    s_status = HA_STATUS_CONFIG_REQUIRED;

    if (!ha_ui_dashboard_layout(240, 320, &s_layout)) {
        ESP_LOGE(TAG, "dashboard layout does not fit the display");
        return;
    }

    // LVGL uses a fixed 24 KiB pool independent of the general heap.
    // Register one extra pool for the dashboard, room overlay.
    static _Alignas(8) unsigned char display_pool[8192];
    static lv_mem_pool_t added;
    if (!added) added=lv_mem_add_pool(display_pool,sizeof(display_pool));
    atomic_store(&off_reply,OFF_IDLE);
    off_display=OFF_IDLE;
    off_ticks=0;
    verify_off=false;
    s_screen = ha_ui_screen_create();
    ha_ui_header_create(s_screen, "Pocket Control", &s_header);

    s_portal_panel = ha_ui_card_create(
        s_screen, s_layout.portal.x, s_layout.portal.y,
        s_layout.portal.width, s_layout.portal.height);
    lv_obj_set_style_bg_color(s_portal_panel, lv_color_hex(HA_UI_SURFACE_ALT), 0);
    s_portal_label = lv_label_create(s_portal_panel);
    lv_obj_set_pos(s_portal_label, 14, 13);
    lv_obj_set_size(s_portal_label, s_layout.portal.width - 28,
                    s_layout.portal.height - 26);
    lv_label_set_long_mode(s_portal_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(s_portal_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(s_portal_label, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_portal_label, lv_color_hex(HA_UI_TEXT), 0);
    lv_obj_add_flag(s_portal_panel, LV_OBJ_FLAG_HIDDEN);

    for (size_t i = 0; i < s_entity_count; i++) create_row(s_screen, i);

    if (s_entity_count == 0) {
        lv_obj_t *empty_card = ha_ui_card_create(
            s_screen, s_layout.portal.x, s_layout.portal.y,
            s_layout.portal.width, s_layout.portal.height);
        s_empty_label = lv_label_create(empty_card);
        lv_obj_set_width(s_empty_label, s_layout.portal.width - 32);
        lv_obj_set_style_text_align(s_empty_label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_color(s_empty_label, lv_color_hex(HA_UI_TEXT), 0);
        lv_label_set_text(s_empty_label,
                          "No entities configured\nOpen the pairing page");
        lv_obj_center(s_empty_label);
    }

    s_help_label = ha_ui_card_create(
        s_screen, s_layout.footer.x, s_layout.footer.y,
        s_layout.footer.width, s_layout.footer.height);
    lv_obj_set_style_radius(s_help_label, 12, 0);
    lv_obj_set_style_bg_color(s_help_label, lv_color_hex(HA_UI_SURFACE_ALT), 0);
    lv_obj_t *help_text = lv_label_create(s_help_label);
    lv_obj_set_size(help_text, s_layout.footer.width - 16, 18);
    lv_obj_center(help_text);
    lv_label_set_long_mode(help_text, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(help_text, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(help_text, lv_color_hex(HA_UI_TEXT_MUTED), 0);
    dash_hint=help_text;
    lv_label_set_text(help_text,use_overview ? "Hold OK: all lights off" : "Hold UP for rooms");

    render_status();
    render_rows();
    refresh_battery();
    room_init();
    lv_screen_load(s_screen);

    s_ui_queue = xQueueCreate(HA_UI_QUEUE_LENGTH, sizeof(ha_ui_event_t));
    s_action_queue = xQueueCreate(HA_ACTION_QUEUE_LENGTH, sizeof(ha_action_t));
    s_network_events = xEventGroupCreate();
    s_worker_stopped = xSemaphoreCreateBinary();
    s_ui_timer = lv_timer_create(ui_tick, 40, NULL);
    s_power_timer = lv_timer_create(power_tick, 1000, NULL);

    if (!configuration_valid() || !s_ui_queue || !s_action_queue ||
        !s_network_events || !s_worker_stopped) {
        s_status = HA_STATUS_CONFIG_REQUIRED;
        render_status();
        return;
    }

    BaseType_t created = xTaskCreate(network_task, "ha_network", 10240, NULL, 4,
                                     &s_worker_task);
    if (created != pdPASS) {
        s_worker_task = NULL;
        s_status = HA_STATUS_HA_UNAVAILABLE;
        render_status();
    }
}

void home_assistant_app_stop(void)
{
    if (s_ui_timer) {
        lv_timer_delete(s_ui_timer);
        s_ui_timer = NULL;
    }
    atomic_store(&sleep_pending,false);
    if (s_power_timer) {
        lv_timer_delete(s_power_timer);
        s_power_timer = NULL;
    }
    if (s_worker_task && s_network_events) {
        xEventGroupSetBits(s_network_events, HA_STOP_BIT);
        if (xSemaphoreTake(s_worker_stopped, pdMS_TO_TICKS(6000)) != pdTRUE) {
            ESP_LOGE(TAG, "network task did not stop; keeping UI resources alive");
            return;
        }
    }
    if (heat_cache) { vQueueDelete(heat_cache); heat_cache=NULL; }
    if (lights_cache) { vQueueDelete(lights_cache); lights_cache=NULL; }
    if (room_results) { vQueueDelete(room_results); room_results=NULL; }
    if (s_ui_queue) {
        vQueueDelete(s_ui_queue);
        s_ui_queue = NULL;
    }
    if (s_action_queue) {
        vQueueDelete(s_action_queue);
        s_action_queue = NULL;
    }
    if (s_network_events) {
        vEventGroupDelete(s_network_events);
        s_network_events = NULL;
    }
    if (s_worker_stopped) {
        vSemaphoreDelete(s_worker_stopped);
        s_worker_stopped = NULL;
    }
    if (s_screen) {
        lv_obj_delete(s_screen);
        s_screen = NULL;
    }
    memset(s_rows, 0, sizeof(s_rows));
    memset(s_names, 0, sizeof(s_names));
    memset(s_states, 0, sizeof(s_states));
    memset(s_units, 0, sizeof(s_units));
    memset(s_accent_dots, 0, sizeof(s_accent_dots));
    memset(&s_header, 0, sizeof(s_header));
    s_empty_label = s_portal_panel = s_portal_label = s_help_label = NULL;
    memset(s_auth_ap_ssid, 0, sizeof(s_auth_ap_ssid));
    memset(s_auth_ap_password, 0, sizeof(s_auth_ap_password));
}

// Reuse dashboard labels so refreshes update either layout in place.
static void phone_layout(void)
{
    for (size_t i=0;i<s_entity_count;i++) {
        if (phone_focus && i!=s_selection) {
            lv_obj_add_flag(s_rows[i],LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        const ha_ui_rect_t *r=phone_focus ? &s_layout.portal : &s_layout.tiles[i];
        lv_obj_remove_flag(s_rows[i],LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(s_rows[i],r->x,r->y);
        lv_obj_set_size(s_rows[i],r->width,r->height);
        lv_obj_set_width(s_names[i],r->width-34);
        lv_obj_set_width(s_states[i],r->width-16);
        lv_obj_set_width(s_units[i],r->width-16);
        lv_obj_set_y(s_states[i],phone_focus ? r->height/2-22 : 35);
        lv_obj_set_y(s_units[i],phone_focus ? r->height/2+12 : 67);
        render_row(i);
    }
    render_status();
}

bool home_assistant_app_key(bsp_btn_t btn, bsp_btn_ev_t event)
{
    if (!s_screen || (event != BSP_BTN_CLICK && event != BSP_BTN_LONG)) {
        return false;
    }

    atomic_store(&sleep_pending,false);
    s_idle_seconds = 0;
    if (wake_guard) return false;
    if (s_dimmed) {
        bool was_dark=brightness==0;
        brightness=100;
        bsp_display_backlight(100);
        s_dimmed = false;
        if (was_dark || event!=BSP_BTN_CLICK || (btn!=BSP_BTN_UP && btn!=BSP_BTN_DOWN) ||
            (s_status!=HA_STATUS_LINK_LIVE && s_status!=HA_STATUS_LINK_WAIT && s_status!=HA_STATUS_LINK_ERROR))
            return false;
    }
    bool phone=s_status==HA_STATUS_LINK_WAIT || s_status==HA_STATUS_LINK_LIVE || s_status==HA_STATUS_LINK_ERROR;
    bool live=s_status==HA_STATUS_LINK_LIVE;
    if (use_overview && view==FAVORITES && !confirm_ticks && s_selection==1 &&
        btn==BSP_BTN_OK && event==BSP_BTN_LONG) {
        stay_awake=!stay_awake;
        lv_label_set_text(dash_hint,stay_awake ? "Stay awake ON" : "Battery mode ON");
        return false;
    }
    if (phone && !confirm_ticks) {
        if (view!=FAVORITES || (event==BSP_BTN_LONG && btn==BSP_BTN_UP && live)) {
            if (live) room_key(btn,event);
            return false;
        }
        if (event==BSP_BTN_CLICK && s_entity_count) {
            if (btn==BSP_BTN_OK) phone_focus=!phone_focus;
            else if (btn==BSP_BTN_UP || btn==BSP_BTN_DOWN)
                s_selection=ha_selection_move(s_selection,s_entity_count,btn==BSP_BTN_UP ? -1 : 1);
            phone_layout();
            return false;
        }
        if (event==BSP_BTN_LONG && ((btn==BSP_BTN_OK && s_selection==3) || (!live && btn==BSP_BTN_UP))) {
            esp_restart();
            return false;
        }
        if (!(live && event==BSP_BTN_LONG && btn==BSP_BTN_OK && !s_selection))
            return event==BSP_BTN_LONG && btn==BSP_BTN_DOWN;
    }
    if (confirm_ticks) {
        confirm_ticks=0;
        lv_label_set_text(dash_hint,"Hold OK: all lights off");
        if (btn==BSP_BTN_OK && event==BSP_BTN_CLICK && s_selection==0 &&
            use_overview && (live || s_status==HA_STATUS_ONLINE) && s_action_queue) {
            ha_action_t job={.kind=HA_ACTION_ALL_OFF,.queued_at=xTaskGetTickCount()};
            atomic_store(&off_reply,OFF_PENDING);
            if (xQueueSendToFront(s_action_queue,&job,0)==pdTRUE) { if (!phone) s_status=HA_STATUS_SENDING; }
            else atomic_store(&off_reply,OFF_EXPIRED);
        } else if (btn==BSP_BTN_OK && event==BSP_BTN_CLICK) {
            atomic_store(&off_reply,OFF_EXPIRED);
        }
        render_status();
        return false;
    }
    if (event == BSP_BTN_LONG && btn == BSP_BTN_DOWN) {
        return true;
    }
    if (room_results && s_action_queue &&
        (view != FAVORITES || (event == BSP_BTN_LONG && btn == BSP_BTN_UP))) {
        room_key(btn,event);
        return false;
    }
    if (use_overview && s_selection==0 && event==BSP_BTN_LONG && btn==BSP_BTN_OK) {
        if (!off_busy() && (live || s_status==HA_STATUS_ONLINE) && s_entities[0].available) {
            confirm_ticks=125;
            lv_label_set_text(dash_hint,"OK confirm   Arrows cancel");
            render_status();
        }
        return false;
    }
    if (event == BSP_BTN_LONG && btn == BSP_BTN_OK) {
        if (use_overview && s_selection==3) {
            request_phone();
            return false;
        }
        ha_action_t action = { .kind = HA_ACTION_REFRESH };
        if (s_action_queue) xQueueSend(s_action_queue, &action, 0);
        return false;
    }
    if (event != BSP_BTN_CLICK || s_entity_count == 0) return false;

    size_t previous = s_selection;
    if (btn == BSP_BTN_UP) s_selection = ha_selection_move(s_selection, s_entity_count, -1);
    if (btn == BSP_BTN_DOWN) s_selection = ha_selection_move(s_selection, s_entity_count, 1);
    if (previous != s_selection) {
        if (use_overview) lv_label_set_text(dash_hint,s_selection==0 ?
            "Hold OK: all lights off" : s_selection==1 ? (stay_awake ? "Hold OK: battery mode" : "Hold OK: stay awake") : s_selection==3 ? "Hold OK: phone link" : "Hold OK: refresh");
        render_row(previous);
        render_row(s_selection);
    }
    if (btn == BSP_BTN_OK) {
        if (use_overview && room_results && s_action_queue) {
            static const unsigned links[]={0,ROOM_WEATHER,DASH_WATER,DASH_EV};
            section=links[s_selection];
            const char *label=s_entities[s_selection].name;
            if (!strcmp(label,"Inside")) section=DASH_CLIMATE;
            if (!strcmp(label,"Home")) section=DASH_PEOPLE;
            prefetched=false;
            pending_ticks=0;
            view=MENU;
            room_key(BSP_BTN_OK,BSP_BTN_CLICK);
            direct_open=true;
            return false;
        }
        if (!ha_entity_can_toggle(s_entities[s_selection].kind)) {
            s_status = HA_STATUS_READ_ONLY;
            render_status();
            return false;
        }
        ha_action_t action = {
            .kind = HA_ACTION_TOGGLE,
            .queued_at = xTaskGetTickCount(),
            .index = s_selection,
        };
        if (s_action_queue && xQueueSend(s_action_queue, &action, 0) == pdTRUE) {
            s_status = HA_STATUS_SENDING;
            render_status();
        }
    }
    return false;
}
