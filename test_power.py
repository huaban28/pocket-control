"""Exercise the real dashboard timer and sleep worker without sleeping hardware."""
from pathlib import Path
import subprocess
import tempfile

source = Path("src/main/home_assistant_app.c").read_text(encoding="utf8")
worker = source[source.index("static void sleep_worker"):source.index("static void post_status", source.index("static void sleep_worker"))]
c = r"""
#include <stdatomic.h>
#include <assert.h>
#include <stdio.h>
#include "power_policy.h"
typedef int lv_timer_t;
#define ESP_LOGI(...) ((void)0)
#define ESP_OK 0
#define pdPASS 1
#define pdMS_TO_TICKS(t) (t)
#define KEY_GPIO 0
#define CONFIG_HA_DIM_AFTER_SECONDS 30
#define CONFIG_HA_DIM_BRIGHTNESS 10
#define ESP_GPIO_WAKEUP_GPIO_LOW 0
#define ESP_SLEEP_WAKEUP_GPIO 7
#define PHONE_BOOT_MAGIC 42
enum {HA_STATUS_LINK_WAIT=1,HA_STATUS_LINK_LIVE,HA_STATUS_LINK_ERROR};
static unsigned s_idle_seconds,brightness=100,phone_boot,s_status;
static bool stay_awake,wake_guard,s_dimmed,usb,busy,plug_during_arm;
static atomic_bool sleep_pending;
static int sleeps,armed,screen=100,mv=2600,arm_result,queued;
static int bsp_button_read_mv(void){return mv;}
static int gpio_input_enable(int gpio){assert(gpio==0);return 0;}
static int esp_deep_sleep_enable_gpio_wakeup(unsigned mask,int mode){
    assert(mask==1 && mode==0);
    if(plug_during_arm)usb=true;
    if(!arm_result)armed=1;
    return arm_result;
}
static void esp_sleep_disable_wakeup_source(int source){armed=0;}
static void esp_deep_sleep_start(void){assert(armed && !usb && !screen);sleeps++;}
static void bsp_display_backlight(int b){screen=b;}
static bool usb_serial_jtag_is_connected(void){return usb;}
static bool off_busy(void){return busy;}
#define vTaskDelay(ms) ((void)0)
#define vTaskDelete(t) ((void)0)
#define xTaskCreate(f,n,s,a,p,h) (++queued, pdPASS)
""" + worker + r"""
static void ticks(int n){while(n--)power_tick(NULL);}
int main(void){
    usb=true;ticks(1200);assert(screen==100 && !queued);
    usb=false;ticks(29);assert(screen==100);ticks(1);assert(screen==10);
    ticks(89);assert(screen==10);ticks(1);assert(!screen && s_dimmed);
    usb=true;ticks(1);assert(screen==100 && !s_dimmed && !s_idle_seconds);
    usb=false;stay_awake=true;ticks(1000);assert(screen==100 && !queued);
    stay_awake=false;ticks(899);assert(!screen && !queued);
    busy=true;ticks(1);assert(!queued);
    busy=false;ticks(1);assert(queued==1 && sleep_pending);
    mv=0;sleep_worker(NULL);assert(!sleeps && !sleep_pending);
    mv=2600;arm_result=1;ticks(1);sleep_worker(NULL);assert(!sleeps);
    arm_result=0;plug_during_arm=true;ticks(1);sleep_worker(NULL);assert(!sleeps && !armed);
    ticks(1);assert(screen==100);
    usb=false;plug_during_arm=false;s_status=HA_STATUS_LINK_LIVE;
    ticks(900);sleep_worker(NULL);assert(sleeps==1 && phone_boot==PHONE_BOOT_MAGIC);
    s_status=0;ticks(1);sleep_worker(NULL);assert(sleeps==2 && !phone_boot);
    puts("Power task passed: dim, dark, USB, manual override, busy, held key, wake failure, plug race and both transports");
}
"""
with tempfile.TemporaryDirectory() as tmp:
    src=Path(tmp)/"power.c"
    src.write_text(c)
    exe=src.with_suffix(".exe")
    subprocess.run(["../pocket-tools/ziglang/zig.exe","cc","-Isrc/main",src,"-o",exe],check=True)
    subprocess.run([exe],check=True)
