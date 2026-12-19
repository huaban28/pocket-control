"""Host-test the actual device key handler with mock queues, display and buttons."""
from pathlib import Path
import subprocess, tempfile
source=Path("src/main/pocket_rooms.inc").read_text()
def block(start,end):
    return source[source.index(start):source.index(end,source.index(start))]
test=r"""
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ha_dashboard_model.h"
#include "room_queries.h"
typedef struct {char id[64];bool available;} ha_entity_t;
typedef enum {BSP_BTN_OK,BSP_BTN_UP,BSP_BTN_DOWN} bsp_btn_t;
typedef enum {BSP_BTN_CLICK,BSP_BTN_LONG} bsp_btn_ev_t;
typedef void *QueueHandle_t;
""" + block("typedef struct {","static lv_obj_t") + block("static bool valid_target","static void room_receive") + r"""
static unsigned requests,changes;
static void room_request(const char *target){
    requests++;
    if (target) {assert(!strcmp(target,"light.desk")); changes++;}
}
static void room_draw(void){}
#define pdTRUE 1
#define ESP_LOGI(...)
static room_result_t reply;
static int incoming;
static int xQueueReceive(void *queue,room_result_t *next,int wait) {
    if(!incoming)return 0;
    *next=reply;
    incoming=0;
    return 1;
}
""" + block("static void room_tick","static void room_key") + block("static void room_key","static void room_init") + r"""
int main(void) {
    assert(valid_target("light.desk") && valid_target("switch.desk_1"));
    assert(!valid_target("sensor.test") && !valid_target("light.desk,light.fan"));
    assert(!valid_target("switch.") && !valid_target("light.other.test"));
    for (size_t i=0;i<ROOM_COUNT;i++){
        char query[2048];
        int n=snprintf(query,sizeof(query),room_format,room_filters[i],12u);
        assert(n>0 && n<2048 && strstr(query,"ns.count >= 12"));
        assert(room_titles[i][0]);
    }
    room_key(BSP_BTN_UP,BSP_BTN_LONG);
    assert(view==MENU && requests==1 && changes==0);
    room_key(BSP_BTN_OK,BSP_BTN_CLICK);
    assert(view==DETAIL && requests==1);
    room_key(BSP_BTN_UP,BSP_BTN_LONG);
    assert(view==MENU && requests==2);
    pending_ticks=ROOM_TIMEOUT;
    requests=0;
    room_key(BSP_BTN_UP,BSP_BTN_CLICK);
    assert(section==ROOM_COUNT-1);
    room_key(BSP_BTN_DOWN,BSP_BTN_CLICK);
    assert(!section && !requests);
    room_key(BSP_BTN_OK,BSP_BTN_CLICK);
    assert(view==DETAIL && requests==1 && changes==0);
    shown.total=6; shown.count=4;
    room_key(BSP_BTN_UP,BSP_BTN_CLICK);
    assert(offset==4 && position==1 && requests==2);
    shown.count=2;
    room_key(BSP_BTN_DOWN,BSP_BTN_CLICK);
    assert(!offset && !position && requests==3);
    shown.count=4;
    room_key(BSP_BTN_OK,BSP_BTN_CLICK);
    assert(!changes);
    strcpy(shown.items[0].id,"light.desk");
    shown.items[0].available=true;
    shown.error="stale";
    room_key(BSP_BTN_OK,BSP_BTN_CLICK);
    assert(!changes);
    shown.error=0; room_key(BSP_BTN_OK,BSP_BTN_CLICK);
    assert(changes==1);
    pending_ticks=2;
    room_key(BSP_BTN_OK,BSP_BTN_CLICK);
    assert(changes==1);
    room_key(BSP_BTN_UP,BSP_BTN_LONG);
    room_key(BSP_BTN_UP,BSP_BTN_LONG);
    assert(view==FAVORITES && changes==1);
    room_results=&reply;
    view=DETAIL;
    pending_ticks=1;
    shown.count=shown.total=1;
    shown.items[0].available=true;
    position=offset=section=0;
    room_tick();
    assert(shown.count==1 && shown.error && pending_ticks==0);
    unsigned before=requests;
    room_key(BSP_BTN_OK,BSP_BTN_CLICK);
    assert(requests==before+1 && changes==1);
    incoming=1;
    reply.ticket=ticket;
    reply.error="HTTP failure";
    room_tick();
    assert(shown.error && shown.count==1);
    for(int i=0;i<125;i++)room_tick();
    assert(requests==before+2 && changes==1);
    incoming=1;
    reply.error=NULL;
    reply.total=reply.count=2;
    room_tick();
    assert(!shown.error && shown.count==2);
    puts("Timeout, cached read-only rows, automatic retry and recovery passed");
    puts("Native room keys, paging, request formatting and toggle restrictions passed");
}
"""
with tempfile.TemporaryDirectory() as tmp:
    src=Path(tmp)/"native.c"
    src.write_text(test)
    exe=src.with_suffix(".exe")
    subprocess.run(["../pocket-tools/ziglang/zig.exe","cc","-Isrc/main",src,"src/main/ha_dashboard_model.c","-o",exe],check=True)
    subprocess.run([exe],check=True)
