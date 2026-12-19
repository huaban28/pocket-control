from firmware_rooms import patterns,prefix,suffix,query_start
from jinja2 import Environment, StrictUndefined
import json
from datetime import datetime
from pathlib import Path
env=Environment(undefined=StrictUndefined)
def row(key,value):
    return dict(entity_id=key,name=key,domain=key.split(".")[0],attributes={},state=value)
states=[row(f"light.office_{i}","on") for i in range(7)]+[row("binary_sensor.flume_leak","on"),row("binary_sensor.basement_leak","on"),row("sensor.flume_current","0.4"),row("sensor.printer","20")]
class States(list):
    def __getattr__(self,domain):
        return [s for s in self if s["domain"]==domain]
states=States(states)
for title,expr in patterns.items():
    for offset in (0,4):
        query=query_start(title)+suffix.replace("OFFSET",str(offset))
        assert len(query)<2048
        data=env.from_string(query).render(states=states,now=datetime.now)
        assert data.startswith('PC1:')
        total,rows,clock=json.loads(data[4:])
        assert len(clock)==5
        assert len(rows)<=4
        if title in ("Office","Lights on","All lights"):
            assert total==7 and len(rows)==min(7-offset,4)
            assert rows[0][0]==f"light.office_{offset}"
        if title in ("3D Printer","Water / Flume"): assert total==1
print(len(patterns),"groups passed, two offsets each")

def selected(title,rows):
    q=query_start(title)+suffix.replace("OFFSET","0")
    raw=env.from_string(q).render(states=States(rows),now=datetime.now)
    return [r[0] for r in json.loads(raw[4:])[1]]
samples=[row("sensor.main_zone_outdoor_temperature","46"),row("sensor.main_zone_inside_temperature","65"),
         row("sensor.main_zone_outdoor_unit_lockout","ok"),row("weather.home","sunny"),row("light.front_porch","off"),
         row("sensor.fnos_cpu","23"),row("sensor.aoostar_disk","31"),row("sensor.system_monitor_memory_usage","32"),
         row("switch.nas_shutdown","off")]
assert selected("Weather",samples)==["sensor.main_zone_outdoor_temperature","weather.home"]
assert selected("NAS",samples)==["sensor.fnos_cpu","sensor.aoostar_disk","sensor.system_monitor_memory_usage"]
print("Outdoor temperature, weather, NAS and exclusion tests passed")

q=query_start('NAS')+suffix.replace('OFFSET','0')
test=env.from_string(q).render(states=States([row("sensor.custom_load","18")]),now=datetime.now,
     integration_entities=lambda integration:["sensor.custom_load"] if integration=="systemmonitor" else [])
assert json.loads(test[4:])[0]==1
print("Custom integration entity matched")

samples=[row("binary_sensor.flume_home_high_flow","on"),row("binary_sensor.flume_home_leak_detected","on"),
         row("binary_sensor.flume_home_leak","off"),row("sensor.flume_current","0.3"),
         row("binary_sensor.basement_leak","on"),row("sensor.flume_current_day","2")]
assert "Water alerts" not in patterns
assert selected("Water / Flume",samples)==["sensor.flume_current","sensor.flume_current_day"]
assert selected("Sensors",samples)==["sensor.flume_current","binary_sensor.basement_leak","sensor.flume_current_day"]
print("Flume alert filtering and unrelated water sensor tests passed")
