// Phone link. NimBLE owns all frame assembly and authentication.
// Only authenticated snapshots cross the queue. Commands expire and are consumed once.
#include "esp_random.h"
#include "esp_system.h"
#include "host/ble_gap.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "mbedtls/gcm.h"
#include "mbedtls/sha256.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#define LINK_UUID(n) BLE_UUID128_INIT(0x7a,0xa1,0x30,0xd2,0xab,0x4f,0x92,0x90,0x2b,0x40,0xb5,0x93,n,0xf8,0xfc,0x89)
static const ble_uuid128_t link_service=LINK_UUID(0),link_data=LINK_UUID(1);
// The phone supplies a fresh challenge before each read. Only a single
// authenticated reply is accepted against the Passport's return challenge.
static uint8_t link_addr,link_nonce[16],link_key[32],link_frame[1536],link_request[160];
static unsigned link_len,request_len;
static bool link_ready,authenticated;
static QueueHandle_t link_inbox;
static char link_plain[1509];
static ha_action_t active_job,received_job;
static TickType_t dashboard_at,request_at;
static atomic_uint connection_epoch;
// A zero timestamp means initial pairing or connected. Only start the grace
// period after an actual disconnect, never just because no phone is nearby.
static atomic_uint lost_at;
static bool wifi_due(uint32_t now,uint32_t lost,uint32_t grace)
{
    return lost!=0 && (uint32_t)(now-lost)>=grace;
}
static unsigned received_epoch;
static atomic_bool processing;

static int make_request(const uint8_t *challenge)
{
    request_len=0;
    link_ready=false;
    link_len=0;
    uint8_t msg[128];
    esp_fill_random(msg,16);
    memcpy(link_nonce,msg,16);
    int n=0;
    TickType_t now=xTaskGetTickCount();
    active_job=(ha_action_t){.kind=HA_ACTION_REFRESH};
    if (atomic_load(&processing)) n=snprintf((char*)msg+16,112,"I");
    else if (authenticated && xQueueReceive(s_action_queue,&active_job,0)==pdTRUE) {
        bool expired=now-active_job.queued_at>pdMS_TO_TICKS(2000);
        if (active_job.kind==HA_ACTION_ALL_OFF) {
            if (expired || atomic_load(&off_reply)!=OFF_PENDING) {
                atomic_store(&off_reply,OFF_EXPIRED);
                n=snprintf((char*)msg+16,112,"I");
            } else n=snprintf((char*)msg+16,112,"A");
        } else if (active_job.kind==HA_ACTION_ROOM && active_job.index<ROOM_COUNT) {
            if (expired || !valid_target(active_job.target)) active_job.target[0]=0;
            n=snprintf((char*)msg+16,112,"R %u %u %s",(unsigned)active_job.index,active_job.offset,active_job.target);
        }
    } else if (authenticated && now-dashboard_at<pdMS_TO_TICKS(15000))
        n=snprintf((char*)msg+16,112,"I");
    if (!n) n=snprintf((char*)msg+16,112,"D");
    if (n<1 || n>=112) return BLE_ATT_ERR_UNLIKELY;
    esp_fill_random(link_request,12);
    mbedtls_gcm_context ctx;
    mbedtls_gcm_init(&ctx);
    int rc=mbedtls_gcm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,link_key,256);
    if (!rc) rc=mbedtls_gcm_crypt_and_tag(&ctx,MBEDTLS_GCM_ENCRYPT,n+16,
        link_request,12,challenge,16,msg,link_request+12,16,link_request+28+n);
    mbedtls_gcm_free(&ctx);
    if (rc) return BLE_ATT_ERR_UNLIKELY;
    request_len=n+44;
    request_at=now;
    link_ready=msg[16]!='I';
    return 0;
}

static int link_access(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg)
{
    if (ctxt->op==BLE_GATT_ACCESS_OP_READ_CHR)
        return !request_len || os_mbuf_append(ctxt->om,link_request,request_len) ? BLE_ATT_ERR_UNLIKELY : 0;
    uint8_t part[20];
    uint16_t n=0;
    if (ctxt->op!=BLE_GATT_ACCESS_OP_WRITE_CHR ||
        ble_hs_mbuf_to_flat(ctxt->om,part,sizeof(part),&n) || n<3)
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    if (n==17 && part[0]==255) return make_request(part+1);
    if (!link_ready || part[0]*18!=link_len || part[1]>1 || (!part[1] && n!=20) ||
        link_len+n-2>sizeof(link_frame)) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    memcpy(link_frame+link_len,part+2,n-2);
    link_len+=n-2;
    if (!part[1]) return 0;
    link_ready=false;
    if (link_len<32 || xTaskGetTickCount()-request_at>pdMS_TO_TICKS(11000)) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    size_t size=link_len-28;
    mbedtls_gcm_context ctx;
    mbedtls_gcm_init(&ctx);
    int rc=mbedtls_gcm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,link_key,256);
    if (!rc) rc=mbedtls_gcm_auth_decrypt(&ctx,size,link_frame,12,link_nonce,16,
        link_frame+12+size,16,link_frame+12,(unsigned char *)link_plain);
    mbedtls_gcm_free(&ctx);
    if (rc) return BLE_ATT_ERR_UNLIKELY;
    link_plain[size]=0;
    if (!memcmp(link_plain,"PC2:",4)) {
        authenticated=true;
        dashboard_at=xTaskGetTickCount();
    }
    received_epoch=atomic_load(&connection_epoch);
    received_job=active_job;
    atomic_store(&processing,true);
    xQueueOverwrite(link_inbox,link_plain);
    return 0;
}

static const struct ble_gatt_svc_def link_services[]={
    {.type=BLE_GATT_SVC_TYPE_PRIMARY,.uuid=&link_service.u,
     .characteristics=(struct ble_gatt_chr_def[]){
        {.uuid=&link_data.u,.access_cb=link_access,.flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_WRITE},{0}}},
    {0}
};
static int link_event(struct ble_gap_event *ev,void *arg);
static void link_advertise(void)
{
    struct ble_hs_adv_fields fields={0};
    fields.flags=BLE_HS_ADV_F_DISC_GEN|BLE_HS_ADV_F_BREDR_UNSUP;
    fields.uuids128=&link_service;
    fields.num_uuids128=fields.uuids128_is_complete=1;
    struct ble_gap_adv_params params={0};
    params.conn_mode=BLE_GAP_CONN_MODE_UND;
    params.disc_mode=BLE_GAP_DISC_MODE_GEN;
    if (ble_hs_util_ensure_addr(0) || ble_hs_id_infer_auto(0,&link_addr) ||
        ble_gap_adv_set_fields(&fields) ||
        ble_gap_adv_start(link_addr,NULL,BLE_HS_FOREVER,&params,link_event,NULL))
        post_status(HA_STATUS_LINK_ERROR);
    else ESP_LOGI(TAG,"Phone link advertising");
}
static int link_event(struct ble_gap_event *ev,void *arg)
{
    if (ev->type==BLE_GAP_EVENT_CONNECT && !ev->connect.status) {
        atomic_store(&lost_at,0);
        ESP_LOGI(TAG,"Phone link connected");
    }
    if (ev->type==BLE_GAP_EVENT_DISCONNECT) {
        uint32_t now=xTaskGetTickCount();
        atomic_store(&lost_at,now ? now : UINT32_MAX);
        ESP_LOGI(TAG,"Phone disconnected, checking again in 8 seconds");
    }
    if (ev->type==BLE_GAP_EVENT_DISCONNECT ||
        (ev->type==BLE_GAP_EVENT_CONNECT && ev->connect.status)) {
        link_ready=authenticated=false;
        request_len=0;
        atomic_fetch_add(&connection_epoch,1);
        xQueueReset(s_action_queue);
        if (off_busy()) atomic_store(&off_reply,OFF_UNKNOWN);
        post_status(HA_STATUS_LINK_WAIT);
        link_advertise();
    }
    return 0;
}
static void link_host(void *arg)
{
    nimble_port_run();
    nimble_port_freertos_deinit();
}

// This mode lasts until reboot. Never reconnect Wi-Fi with queued actions.
static void phone_dashboard(char *response)
{
    char material[sizeof(s_config.access_token)+16];
    int n=snprintf(material,sizeof(material),"PocketLink-v2:%s",s_config.access_token);
    link_inbox=xQueueCreate(1,sizeof(link_plain));
    if (!link_inbox || n<=0 || n>=sizeof(material) ||
        mbedtls_sha256((unsigned char *)material,n,link_key,0) || nimble_port_init()!=ESP_OK) goto fail;
    memset(material,0,sizeof(material));
    ble_svc_gap_init();
    ble_svc_gatt_init();
    if (ble_svc_gap_device_name_set("Pocket Link") ||
        ble_gatts_count_cfg(link_services) || ble_gatts_add_svcs(link_services)) goto fail;
    ble_hs_cfg.sync_cb=link_advertise;
    post_status(HA_STATUS_LINK_WAIT);
    atomic_store(&lost_at,0);
    nimble_port_freertos_init(link_host);
    TickType_t last_reply=xTaskGetTickCount();
    for (;;) {
        if (xEventGroupGetBits(s_network_events)&HA_STOP_BIT) esp_restart();
        uint32_t lost=atomic_load(&lost_at);
        if (wifi_due(xTaskGetTickCount(),lost,pdMS_TO_TICKS(8000)) &&
            atomic_compare_exchange_strong(&lost_at,&lost,0)) {
            ESP_LOGI(TAG,"Bluetooth timeout, returning to Wi-Fi");
            xQueueReset(s_action_queue);
            esp_restart();
        }
        if (xQueueReceive(link_inbox,response,pdMS_TO_TICKS(250))!=pdTRUE) {
            if (xTaskGetTickCount()-last_reply>=pdMS_TO_TICKS(35000)) {
                post_status(HA_STATUS_LINK_WAIT);
                last_reply=xTaskGetTickCount();
            }
            continue;
        }
        last_reply=xTaskGetTickCount();
        if (received_epoch==atomic_load(&connection_epoch)) {
            if (received_job.kind==HA_ACTION_ROOM) {
                room_receive(&received_job,response,true);
            } else {
                if (received_job.kind==HA_ACTION_ALL_OFF) {
                    verify_off=!strncmp(response,"PC2:",4);
                    atomic_store(&off_reply,verify_off ? OFF_ACCEPTED : OFF_UNKNOWN);
                }
                if (strncmp(response,"PC2:",4) || !parse_overview(response,true))
                    post_status(HA_STATUS_LINK_ERROR);
            }
            if (received_epoch!=atomic_load(&connection_epoch)) post_status(HA_STATUS_LINK_WAIT);
        }
        atomic_store(&processing,false);
    }
fail:
    ESP_LOGE(TAG,"Phone link failed");
    post_status(HA_STATUS_LINK_ERROR);
}
