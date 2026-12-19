import json,re
from pathlib import Path
from rooms import RULES
from firmware_rooms import patterns
from jinja2 import Environment,StrictUndefined
env=Environment(undefined=StrictUndefined)
env.tests["search"]=lambda s,p:bool(re.search(p,s))
template=Path("overview.jinja").read_text().strip()
compiled=env.from_string(template)
def render(sensors,alerts=[]):
    rows=[dict(entity_id="sensor."+k,name=k,state=v,attributes={"unit_of_measurement":u}) for k,v,u in sensors]
    raw=compiled.render(states=dict(sensor=rows,light=[dict(state="on"),dict(state="off")],person=[],binary_sensor=alerts))
    return json.loads(raw.removeprefix("PC2:"))
data=[("main_zone_outdoor_temperature","51","F"),("flume_sensor_home_current","0.3","gal/min"),("emporia_ev_charger_status","Disconnected","")]
assert [v[1] for v in render(data)]==["1","51","0.3","Disconnected"]
for key in ("binary_sensor.flume_home_high_flow","binary_sensor.flume_sensor_home_leak_detected"):
    assert render(data,[dict(state="on",entity_id=key)])[2]==["Water","0.3","gal/min"]
assert render([])[2][0]=="Home"
out=["#pragma once","static const char overview_body[] = "+json.dumps(json.dumps({"template":template}))+";"]
for label,room in [("WATER","Water / Flume"),("EV","Garage / EV"),("CLIMATE","Heat Pump"),("PEOPLE","People & phones")]:
    out.append(f"#define DASH_{label} {list(patterns).index(room)}")
Path("src/main/overview.h").write_text("\n".join(out)+"\n")
print("Live summary template tests passed")
