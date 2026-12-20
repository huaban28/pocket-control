import tempfile,subprocess
from pathlib import Path
s=Path('src/main/home_assistant_app.c').read_text()
src=r"""
#include <assert.h>
#include <stdatomic.h>
#include "power_policy.h"
static atomic_bool sleep_pending;
static bool wake_guard,stay_awake;
static unsigned brightness=100;
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include "ha_dashboard_model.h"
#include "room_queries.h"
#include "overview.h"
enum {HA_STATUS_LINK_WAIT=100,HA_STATUS_LINK_LIVE,HA_STATUS_LINK_ERROR};
#define esp_restart() ((void)0)
enum {BSP_BTN_UP,BSP_BTN_DOWN,BSP_BTN_OK,BSP_BTN_CLICK,BSP_BTN_LONG,HA_STATUS_ONLINE,HA_STATUS_SENDING,HA_STATUS_READ_ONLY,HA_ACTION_ALL_OFF,HA_ACTION_REFRESH,HA_ACTION_TOGGLE,FAVORITES,MENU};
typedef int esp_err_t,bsp_btn_t,bsp_btn_ev_t;
typedef struct {int kind,queued_at,index;} ha_action_t;
static int s_screen=1,s_idle_seconds,s_dimmed,confirm_ticks,s_selection,s_action_queue=1,s_status=HA_STATUS_ONLINE,use_overview=1,room_results=1,view=FAVORITES,s_entity_count=4,section,prefetched,pending_ticks,direct_open,posted,opened,services;
static struct {bool available; char name[8];int kind;} s_entities[4];
#define xQueueSendToFront xQueueSend
#define ESP_LOGI(...)
static int reply_code=200;
#define xTaskGetTickCount() 1
static int individual,phones,phone_focus;
#define phone_layout() ((void)0)
#define request_phone() (++phones)
#define pdTRUE 1
#define HA_URL_SIZE 320
#define HTTP_METHOD_POST 1
#define ESP_OK 0
#define HA_STATUS_HA_UNAVAILABLE 5
#define bsp_display_backlight(x)
#define lv_label_set_text(a,b)
#define render_status()
#define render_row(x) ((void)0)
#define post_status(x) ((void)0)
#define room_key(b,e) (++opened)
int xQueueSend(int q,ha_action_t *a,int t){if(a->kind==HA_ACTION_ALL_OFF)posted++;if(a->kind==HA_ACTION_TOGGLE)individual++;return 1;}
int build_ha_probe_url(char *url,int size){strcpy(url,"/api/");return 1;}
int http_request(const char *url,int method,const char *body,void *resp,int size,int *code){
 assert(!strcmp(url,"/api/services/light/turn_off"));
 assert(!strcmp(body,"{\"entity_id\":\"all\"}"));*code=reply_code;services++;return reply_code?0:-1;
}
"""+s[s.index('enum { OFF_IDLE'):s.index('static void off_tick(void);')]+s[s.index('static void off_tick(void)\n{'):s.index('static void render_rows')]+s[s.index('static void all_lights_off'):s.index('static unsigned sync_entities')]+s[s.index('bool home_assistant_app_key'):]+"""
#define key home_assistant_app_key
int main(void){
 unsigned idle=0;
 for(unsigned second=1;second<=950;second++){
    idle=power_idle_next(idle,false,false);
    assert(power_brightness(idle,30,10)==(second<30?100:second<120?10:0));
    assert((idle==POWER_SLEEP_SEC)==(second>=900));
 }
 assert(power_idle_next(idle,true,false)==0 && power_idle_next(idle,false,true)==0);
 assert(power_brightness(power_idle_next(450,true,false),30,10)==100);
 s_entities[0].available=true;
 s_selection=1;key(BSP_BTN_OK,BSP_BTN_LONG);assert(stay_awake);
 key(BSP_BTN_OK,BSP_BTN_LONG);assert(!stay_awake);
 s_selection=0;
 wake_guard=true;key(BSP_BTN_DOWN,BSP_BTN_LONG);assert(!opened && !posted);wake_guard=false;
 s_dimmed=1;brightness=0;
 key(BSP_BTN_OK,BSP_BTN_CLICK);assert(brightness==100 && !s_dimmed && !opened && !posted && !individual);
 s_dimmed=1;brightness=0;view=MENU;
 key(BSP_BTN_OK,BSP_BTN_CLICK);assert(!opened && !individual);view=FAVORITES;
 puts("Battery timers, USB, stay-awake and wake-only button checks passed");
 s_status=HA_STATUS_LINK_LIVE;
 key(BSP_BTN_UP,BSP_BTN_LONG);assert(opened==1);opened=0;
 key(BSP_BTN_OK,BSP_BTN_LONG);assert(confirm_ticks && !posted);
 key(BSP_BTN_DOWN,BSP_BTN_CLICK);assert(!confirm_ticks && !posted);
 key(BSP_BTN_OK,BSP_BTN_CLICK);
 assert(phone_focus && !posted && !opened && !confirm_ticks && !individual);
 s_dimmed=1;
 key(BSP_BTN_UP,BSP_BTN_CLICK);assert(s_selection==3 && !s_dimmed);
 key(BSP_BTN_DOWN,BSP_BTN_CLICK);assert(s_selection==0 && phone_focus);
 key(BSP_BTN_OK,BSP_BTN_CLICK);assert(!phone_focus);
 s_status=HA_STATUS_LINK_WAIT;
 key(BSP_BTN_DOWN,BSP_BTN_CLICK);assert(s_selection==1);
 s_status=HA_STATUS_LINK_ERROR;
 key(BSP_BTN_UP,BSP_BTN_CLICK);assert(s_selection==0);
 assert(!posted && !opened && !individual);
 s_status=HA_STATUS_ONLINE;
 key(BSP_BTN_OK,BSP_BTN_CLICK);assert(opened==1 && !posted && !confirm_ticks);
 view=FAVORITES;
 key(BSP_BTN_OK,BSP_BTN_LONG);assert(!posted && confirm_ticks);
 key(BSP_BTN_UP,BSP_BTN_CLICK);assert(!confirm_ticks);
 use_overview=0; s_entities[0].kind=HA_ENTITY_SWITCH;
 key(BSP_BTN_OK,BSP_BTN_CLICK);assert(individual==1);
 use_overview=1;
 key(BSP_BTN_OK,BSP_BTN_LONG);assert(!posted && !confirm_ticks);
 s_status=HA_STATUS_ONLINE;
 key(BSP_BTN_OK,BSP_BTN_LONG);assert(!posted && confirm_ticks==125);
 key(BSP_BTN_UP,BSP_BTN_CLICK);assert(!posted && !confirm_ticks);
 key(BSP_BTN_OK,BSP_BTN_LONG);key(BSP_BTN_DOWN,BSP_BTN_CLICK);assert(!posted && !confirm_ticks);
 key(BSP_BTN_OK,BSP_BTN_LONG);key(BSP_BTN_OK,BSP_BTN_CLICK);assert(posted==1 && !confirm_ticks);
 assert(off_busy());off_tick();assert(off_display==OFF_PENDING);
 all_lights_off();assert(services==1 && verify_off && off_busy());
 off_tick();assert(off_display==OFF_ACCEPTED);
 for(int i=0;i<300;i++)off_tick();
 assert(!off_busy() && off_display==OFF_UNKNOWN);
 reply_code=403;all_lights_off();off_tick();assert(off_display==OFF_REJECTED && !verify_off);
 reply_code=0;all_lights_off();off_tick();assert(off_display==OFF_UNKNOWN && !verify_off);
 for(int i=1;i<4;i++){s_selection=i;view=FAVORITES;key(BSP_BTN_OK,BSP_BTN_LONG);assert(!confirm_ticks);key(BSP_BTN_OK,BSP_BTN_CLICK);}
 assert(posted==1 && opened==4 && phones==1);
 view=FAVORITES;s_status=HA_STATUS_HA_UNAVAILABLE;s_action_queue=0;s_selection=3;
 key(BSP_BTN_OK,BSP_BTN_LONG);assert(phones==2 && posted==1);
 puts("Mock-only: four shortcuts, both cancels, hold/confirm and light service body passed");
}
"""
with tempfile.TemporaryDirectory() as tmp:
    c=Path(tmp)/"test.c"
    c.write_text(src)
    exe=c.with_suffix(".exe")
    subprocess.run(["../pocket-tools/ziglang/zig.exe","cc","-Isrc/main",c,"src/main/ha_dashboard_model.c","-o",exe],check=True)
    subprocess.run([exe],check=True)
