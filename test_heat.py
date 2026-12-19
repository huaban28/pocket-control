from pathlib import Path
from datetime import datetime
from jinja2 import Environment,StrictUndefined
import json
template=Path("heat_pump.jinja").read_text()
def run(zones,sensors,offset=0):
    text=Environment(undefined=StrictUndefined).from_string(template.replace("OFFSET",str(offset))).render(states=dict(climate=zones,sensor=sensors),now=datetime.now)
    assert text.startswith("PC1:")
    return json.loads(text[4:])[:2]
z=dict(entity_id="climate.main_zone",name="Main Zone ZONE Inside",state="heat_cool",attributes=dict(current_temperature=65,hvac_action="idle",target_temp_low=61,target_temp_high=74))
sensors=[dict(entity_id="sensor.main_zone_"+s,name="Main Zone "+s,state="45",attributes={}) for s in ("inside_temperature","outdoor_temperature","odu_status","static_pressure")]
for i in range(2):
    n,rows=run([z],sensors)
    assert n==6 and len(rows)==4 and rows[1][2]=="61 - 74"
    assert len(run([z],sensors,4)[1])==2
assert run([],sensors)[0]==4 and run([z],[])[0]==3
assert run([],[])==[0,[]]
assert run([dict(z,attributes=dict(temperature=66))],sensors)[1][1][2]=="66"
print("Heat Pump: first load, repeat, paging, single/range targets, sensor-only and empty cases passed")
