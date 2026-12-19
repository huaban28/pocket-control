// Room browser. Only the network worker uses HTTP. The LVGL task owns the view.
#include "room_queries.h"
typedef struct {
    unsigned ticket, total, count;
    char clock[6];
    ha_entity_t items[4];
    const char *error;
} room_result_t;
static QueueHandle_t room_results, lights_cache, heat_cache;
static room_result_t shown;
// Durations use the 40 ms LVGL queue timer.
enum { ROOM_TIMEOUT=300, ROOM_REFRESH=750, PREFETCH_TTL=100 };
static bool prefetched, direct_open;
static unsigned ticket, section, position, offset, pending_ticks, age;
static enum { FAVORITES, MENU, DETAIL } view;
static lv_obj_t *overlay, *heading, *hint, *lines[4], *values[4], *cards[4];

static bool valid_target(const char *id)
{
    if (!ha_entity_can_toggle(ha_entity_kind_from_id(id))) return false;
    for (const char *p = strchr(id, '.') + 1; *p; ++p)
        if (!(*p >= 'a' && *p <= 'z') && !(*p >= '0' && *p <= '9') && *p != '_') return false;
    return true;
}

static void room_receive(const ha_action_t *job, char *response, bool phone)
{
    room_result_t result = { .ticket = job->ticket, .error = "Room unavailable" };
    char url[HA_URL_SIZE];
    int code = 0;
    TickType_t started = xTaskGetTickCount();
    if (job->index >= ROOM_COUNT) goto finish;
    if (phone) { code=200; goto decode; }
    if (job->target[0]) {
        char body[96];
        result.error = "Check device state";
        if (!valid_target(job->target) ||
            !ha_build_service_url(s_config.base_url, ha_entity_kind_from_id(job->target), url, sizeof(url))) goto finish;
        snprintf(body, sizeof(body), "{\"entity_id\":\"%s\"}", job->target);
        if (http_request(url, HTTP_METHOD_POST, body, NULL, 0, &code) != ESP_OK ||
            code < 200 || code >= 300) goto finish;
        if (xEventGroupGetBits(s_network_events) & HA_STOP_BIT) return;
    }
    if (!build_ha_probe_url(url, sizeof(url))) goto finish;
    strcat(url, "template"); // URL buffer has 128 bytes beyond the maximum base.
    const bool heating=job->index==DASH_CLIMATE;
    size_t capacity=heating ? sizeof(heat_format)+16 : 2048;
    char *query = malloc(capacity);
    if (!query) goto finish;
    int len = heating ? snprintf(query,capacity,heat_format,job->offset) :
        snprintf(query,capacity,room_format, room_filters[job->index], job->offset);
    cJSON *payload = cJSON_CreateObject();
    if (len > 0 && (size_t)len < capacity && payload) cJSON_AddStringToObject(payload, "template", query);
    free(query);
    char *body = payload ? cJSON_PrintUnformatted(payload) : NULL;
    cJSON_Delete(payload);
    if (!body) goto finish;
    esp_err_t err = http_request(url, HTTP_METHOD_POST, body, response, HA_RESPONSE_SIZE, &code);
    // Only the read-only template POST can be retried. Never resend a toggle.
    if ((err!=ESP_OK || code>=500) && code!=401 && code!=403 &&
        (xEventGroupGetBits(s_network_events)&(HA_WIFI_CONNECTED_BIT|HA_STOP_BIT|HA_RECHECK_BIT))==HA_WIFI_CONNECTED_BIT) {
        code=0;
        err=http_request(url,HTTP_METHOD_POST,body,response,HA_RESPONSE_SIZE,&code);
    }
    cJSON_free(body);
    if (err != ESP_OK || code != 200) {
        if (code==401 || code==403) result.error="Room access denied";
        else if (code==400) result.error="HA query rejected";
        else if (err==ESP_ERR_INVALID_SIZE) result.error="Room data too large";
        else result.error="Room request failed";
        goto finish;
    }
decode:
    if (!strncmp(response,"ERR:",4)) { result.error="Check HA - OK retry"; goto finish; }
    result.error="Invalid room response";
    if (strncmp(response,"PC1:",4)) goto finish;
    cJSON *root = cJSON_Parse(response+4);
    const char *clock = cJSON_GetStringValue(cJSON_GetArrayItem(root,2));
    copy_text(result.clock,sizeof(result.clock),clock);
    cJSON *total = cJSON_GetArrayItem(root, 0);
    cJSON *rows = cJSON_GetArrayItem(root, 1);
    if (!cJSON_IsNumber(total) || !cJSON_IsArray(rows) || total->valueint < 0) goto cleanup;
    result.total = total->valueint;
    cJSON *row;
    cJSON_ArrayForEach(row, rows) {
        if (result.count >= 4 || !cJSON_IsArray(row)) goto cleanup;
        ha_entity_t *item = &result.items[result.count];
        const char *id = cJSON_GetStringValue(cJSON_GetArrayItem(row, 0));
        const char *name = cJSON_GetStringValue(cJSON_GetArrayItem(row, 1));
        const char *state = cJSON_GetStringValue(cJSON_GetArrayItem(row, 2));
        const char *unit = cJSON_GetStringValue(cJSON_GetArrayItem(row, 3));
        if (!id || !name || !state || !unit) goto cleanup;
        if (strlen(id) < sizeof(item->id)) copy_text(item->id,sizeof(item->id),id);
        copy_text(item->name,sizeof(item->name),name);
        copy_text(item->state,sizeof(item->state),state);
        copy_text(item->unit,sizeof(item->unit),unit);
        item->available = valid_target(item->id) && (!strcmp(state,"on") || !strcmp(state,"off"));
        result.count++;
    }
    if (result.count && job->offset+result.count>result.total) goto cleanup;
    if (job->index==ROOM_NAS || job->index==ROOM_WEATHER) {
        unsigned usable=0, weather_entities=0, outdoor_temp=0;
        for (unsigned i=0; i<result.count; i++) {
            ha_entity_t *item=&result.items[i];
            if (strcmp(item->state,"unavailable") && strcmp(item->state,"unknown")) usable++;
            if (!strncmp(item->id,"weather.",8)) weather_entities++;
            if (strstr(item->unit,"\xC2\xB0") || !strcmp(item->unit,"F") || !strcmp(item->unit,"C")) outdoor_temp++;
        }
        ESP_LOGI(TAG, "Panel %s matched=%u usable=%u weather=%u temperatures=%u",
                 job->index==ROOM_NAS ? "NAS":"Weather",result.total,usable,weather_entities,outdoor_temp);
    }
    if (job->index==ROOM_NAS && !result.total && !job->offset) {
        // This measures the HA endpoint, not the host's CPU, RAM or storage.
        result.count=result.total=3;
        strcpy(result.items[0].name,"Home Assistant API");
        strcpy(result.items[0].state,"Reachable");
        strcpy(result.items[1].name,"API response time");
        snprintf(result.items[1].state,sizeof(result.items[1].state),"%lu",
                 (unsigned long)pdTICKS_TO_MS(xTaskGetTickCount()-started));
        strcpy(result.items[1].unit,"ms");
        if (phone) {
            strcpy(result.items[1].name,"Connection");
            strcpy(result.items[1].state,"Phone");
            result.items[1].unit[0]=0;
        }
        strcpy(result.items[2].name,"NAS metrics");
        strcpy(result.items[2].state,"No matching sensors");
    }
    result.error = NULL;
cleanup:
    cJSON_Delete(root);
finish:
    // Report only the transport and decode outcome, never HA payloads.
    ESP_LOGI(TAG, "Room sync HTTP=%d parsed=%d rows=%u total=%u",
             code, result.error==NULL, result.count, result.total);
    if (job->index==DASH_CLIMATE && !job->offset) {
        unsigned valid=0;
        if (!result.error) {
            for (unsigned i=0; i<result.count; ++i)
                if (strcmp(result.items[i].state,"unknown") && strcmp(result.items[i].state,"unavailable")) valid++;
            if (heat_cache && result.count) xQueueOverwrite(heat_cache,&result);
        }
        ESP_LOGI(TAG,"Heat page http=%d parsed=%d rows=%u valid=%u total=%u",
                 code,!result.error,result.count,valid,result.total);
    }
    if (lights_cache && !job->index && !job->offset && !result.error)
        xQueueOverwrite(lights_cache,&result);
    if (job->ticket != 0) xQueueOverwrite(room_results, &result);
}

static void room_fetch(const ha_action_t *job,char *response)
{
    room_receive(job,response,false);
}

static lv_obj_t *room_label(lv_obj_t *parent,int x,int y,int w,uint32_t color)
{
    lv_obj_t *label=lv_label_create(parent);
    lv_obj_set_pos(label,x,y);
    lv_obj_set_size(label,w,21);
    lv_label_set_long_mode(label,LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(label,&lv_font_montserrat_14,0);
    lv_obj_set_style_text_color(label,lv_color_hex(color),0);
    return label;
}

static void room_draw(void)
{
    if (view == FAVORITES) { lv_obj_add_flag(overlay,LV_OBJ_FLAG_HIDDEN); return; }
    lv_obj_remove_flag(overlay,LV_OBJ_FLAG_HIDDEN);
    bool menu = view == MENU;
    unsigned start = section / 4 * 4;
    if (menu) lv_label_set_text_fmt(heading,"Home   %u / %u",section+1,(unsigned)ROOM_COUNT);
    else lv_label_set_text_fmt(heading,"%s   %s",room_titles[section],shown.clock);
    for (unsigned i=0;i<4;i++) {
        bool visible = menu ? start+i<ROOM_COUNT : i<shown.count;
        if (!visible) { lv_obj_add_flag(cards[i],LV_OBJ_FLAG_HIDDEN); continue; }
        lv_obj_remove_flag(cards[i],LV_OBJ_FLAG_HIDDEN);
        ha_ui_card_set_selected(cards[i],menu ? start+i==section : i==position,HA_UI_CYAN);
        if (menu) {
            lv_label_set_text(lines[i],room_titles[start+i]);
            lv_label_set_text(values[i],"");
        } else {
            ha_entity_t *r=&shown.items[i];
            lv_label_set_text(lines[i],r->name);
            lv_label_set_text_fmt(values[i],"%s %s",r->state,r->unit);
        }
    }
    if (!menu && pending_ticks && !shown.count && section==DASH_CLIMATE) {
        lv_obj_remove_flag(cards[0],LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(lines[0],"Loading heat pump...");
        lv_label_set_text(values[0],"Reading Home Assistant");
    }
    if (menu) lv_label_set_text(hint,"OK open   Hold UP home");
    else if (pending_ticks) lv_label_set_text(hint,shown.count ? "Last update - refreshing" : "Updating...");
    else if (shown.error) lv_label_set_text(hint,shown.error);
    else if (!shown.count) lv_label_set_text(hint,section==0 ?
        "No lights on. Hold UP back" : section==DASH_CLIMATE ? "No heat pump readings" : section==ROOM_WEATHER ? "No weather sensors" : "Empty   Hold UP back");
    else lv_label_set_text_fmt(hint,"%u/%u  OK %s  Hold UP back",offset+position+1,shown.total,
                               shown.items[position].available ? "toggle" : "sync");
}

static void room_request(const char *target)
{
    ha_action_t job={.kind=HA_ACTION_ROOM,.index=section,.offset=offset,.ticket=++ticket};
    job.queued_at=xTaskGetTickCount();
    if (target) copy_text(job.target,sizeof(job.target),target);
    else if (section==DASH_CLIMATE && !offset && !shown.count && heat_cache) {
        if (xQueuePeek(heat_cache,&shown,0)==pdTRUE) shown.error="Saved - refreshing";
    } else if (!section && !offset && !shown.count && lights_cache) {
        // Cached rows are display-only until the matching fresh reply arrives.
        if (xQueuePeek(lights_cache,&shown,0)==pdTRUE) shown.error="Saved - refreshing";
    }
    age=0;
    if (xQueueSend(s_action_queue,&job,0)==pdTRUE) pending_ticks=ROOM_TIMEOUT;
    else { pending_ticks=0; shown.error="Busy - OK retry"; }
    room_draw();
}

static void room_tick(void)
{
    if (!room_results || view==FAVORITES) return;
    if (view==MENU && !prefetched) return;
    static room_result_t next;
    if (xQueueReceive(room_results,&next,0)==pdTRUE && next.ticket==ticket) {
        if (next.error && shown.count) shown.error="Last update - OK retry";
        else shown=next;
        pending_ticks=age=0;
        if (position>=shown.count) position=0;
        if (shown.error && !shown.count) position=0;
        if (!shown.error && !shown.count && offset) { offset=0; room_request(NULL); return; }
        room_draw();
        if (view==DETAIL && !shown.error)
            ESP_LOGI(TAG,"Room UI applied rows=%u",shown.count);
    } else if (pending_ticks) {
        if (!--pending_ticks) {
            shown.error=shown.count ? "Last update - OK retry" : "Timed out - OK retry";
            room_draw();
        }
    } else if (view==MENU) {
        if (++age>=PREFETCH_TTL) prefetched=false;
    } else if (++age>=(shown.error ? 125 : ROOM_REFRESH)) room_request(NULL);
}

static void room_key(bsp_btn_t btn,bsp_btn_ev_t event)
{
    if (event==BSP_BTN_LONG && btn==BSP_BTN_UP) {
        view = (view==MENU || direct_open) ? FAVORITES : MENU;
        direct_open=false;
        pending_ticks=0;
        prefetched=false;
        if (view==MENU && section==0) {
            // Fetch only the first Lights on page. Never issue a service call here.
            shown=(room_result_t){0};
            position=offset=0;
            prefetched=true;
            room_request(NULL);
        } else room_draw();
        return;
    }
    if (event!=BSP_BTN_CLICK || (view==DETAIL && pending_ticks)) return;
    if (view==MENU) {
        if (btn==BSP_BTN_OK) {
            view=DETAIL;
            offset=position=0;
            bool ready=prefetched && section==0 && (pending_ticks || !shown.error);
            prefetched=false;
            if (ready) room_draw();
            else {
                shown=(room_result_t){0};
                room_request(NULL);
            }
        } else {
            prefetched=false;
            pending_ticks=0;
            section=ha_selection_move(section,ROOM_COUNT,btn==BSP_BTN_UP ? -1:1);
            room_draw();
        }
    } else if (btn==BSP_BTN_OK) {
        ha_entity_t *item=&shown.items[position];
        bool control=shown.count && !shown.error && item->available;
        room_request(control ? item->id : NULL);
    } else if (shown.count) {
        unsigned n=ha_selection_move(offset+position,shown.total,btn==BSP_BTN_UP ? -1:1);
        position=n%4;
        if (n/4!=offset/4) { offset=n/4*4; shown.count=0; room_request(NULL); }
        else room_draw();
    }
}

static void room_init(void)
{
    heat_cache=xQueueCreate(1,sizeof(room_result_t));
    lights_cache=xQueueCreate(1,sizeof(room_result_t));
    room_results=xQueueCreate(1,sizeof(room_result_t));
    prefetched=false;
    direct_open=false;
    view=FAVORITES;
    section=position=offset=pending_ticks=age=0;
    overlay=ha_ui_card_create(s_screen,0,0,240,320);
    lv_obj_set_style_bg_opa(overlay,LV_OPA_COVER,0);
    lv_obj_set_style_radius(overlay,0,0);
    heading=room_label(overlay,13,10,215,HA_UI_CYAN);
    hint=room_label(overlay,10,292,222,HA_UI_TEXT_MUTED);
    for (unsigned i=0;i<4;i++) {
        cards[i]=ha_ui_card_create(overlay,9,37+62*i,218,57);
        lines[i]=room_label(cards[i],9,6,198,HA_UI_TEXT);
        values[i]=room_label(cards[i],9,29,198,HA_UI_CYAN);
    }
    room_draw();
}
