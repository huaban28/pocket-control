#pragma once
#include <stdbool.h>

enum { POWER_DARK_SEC=120, POWER_SLEEP_SEC=900 };

static inline unsigned power_idle_next(unsigned idle,bool usb_host,bool stay_awake)
{
    if (usb_host || stay_awake) return 0;
    return idle<POWER_SLEEP_SEC ? idle+1 : POWER_SLEEP_SEC;
}

static inline unsigned power_brightness(unsigned idle,unsigned dim_after,unsigned dim_level)
{
    if (idle>=POWER_DARK_SEC) return 0;
    return idle>=dim_after ? dim_level : 100;
}
