#include "ha_dashboard_model.h"

#include <assert.h>
#include <string.h>

int main(void)
{
    assert(ha_entity_kind_from_id("light.desk") == HA_ENTITY_LIGHT);
    assert(ha_entity_kind_from_id("switch.fan") == HA_ENTITY_SWITCH);
    assert(ha_entity_kind_from_id("sensor.room_temperature") == HA_ENTITY_SENSOR);
    assert(ha_entity_kind_from_id("binary_sensor.door") == HA_ENTITY_BINARY_SENSOR);
    assert(ha_entity_kind_from_id("climate.study") == HA_ENTITY_CLIMATE);
    assert(ha_entity_kind_from_id("cover.curtain") == HA_ENTITY_OTHER);
    assert(ha_entity_kind_from_id("invalid") == HA_ENTITY_UNKNOWN);
    assert(ha_entity_kind_from_id("light.") == HA_ENTITY_UNKNOWN);

    assert(strcmp(ha_entity_display_name("sensor.room_temperature"), "温度") == 0);
    assert(strcmp(ha_entity_display_name("sensor.room_relative_humidity"), "湿度") == 0);
    assert(strcmp(ha_entity_display_name("sensor.room_co2_density"), "二氧化碳") == 0);
    assert(strcmp(ha_entity_display_name("sensor.room_pm25_density"), "PM2.5") == 0);
    assert(ha_entity_display_name("light.room_temperature") == NULL);
    assert(ha_entity_display_name("sensor.pressure") == NULL);

    assert(ha_entity_can_toggle(HA_ENTITY_LIGHT));
    assert(ha_entity_can_toggle(HA_ENTITY_SWITCH));
    assert(!ha_entity_can_toggle(HA_ENTITY_SENSOR));

    assert(ha_selection_move(0, 4, -1) == 3);
    assert(ha_selection_move(3, 4, 1) == 0);
    assert(ha_selection_move(2, 4, 0) == 2);
    assert(ha_selection_move(7, 4, 0) == 3);
    assert(ha_selection_move(0, 0, 1) == 0);

    char url[160];
    assert(ha_build_state_url("http://home.local:8123/", "sensor.temperature",
                              url, sizeof(url)));
    assert(strcmp(url, "http://home.local:8123/api/states/sensor.temperature") == 0);
    assert(ha_build_service_url("https://home.example", HA_ENTITY_LIGHT,
                                url, sizeof(url)));
    assert(strcmp(url, "https://home.example/api/services/light/toggle") == 0);
    assert(!ha_build_service_url("https://home.example", HA_ENTITY_SENSOR,
                                 url, sizeof(url)));
    assert(!ha_build_state_url("", "sensor.temperature", url, sizeof(url)));

    char small[16];
    assert(!ha_build_state_url("http://home.local", "sensor.temperature",
                               small, sizeof(small)));
    return 0;
}
