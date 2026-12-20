"""Room and system browser. Classification is local and never writes HA settings."""
import re

RULES = {
    "3D Printer": ("anycubic","printer","kobra"),
    "Water · Flume": ("flume",),
    "Garage · EV": ("emporia","ev charger"),
    "Heat Pump": ("main zone","heat pump","odu status"),
    "PC": ("pc","wake pc","waker"),
    "Media": ("samsung","the frame","bedroom clock"),
    "Family Room": ("family room","lv600s"),
    "Living & Dining": ("living","dining"),
    "Kitchen & Media Room": ("kitchen","media room"),
    "Master Suite": ("master","primary bedroom"),
    "Hallway & Entry": ("hallway","hall","foyer","laundry","guest bathroom","entry"),
    "Bedrooms": ("bedroom","guest room"),
    "Office": ("office","desk"),
    "Front Porch": ("front porch","smart bridge"),
}
ALLOWED={"sensor","binary_sensor","switch","light","person","device_tracker","climate","media_player","number","humidifier","weather","fan","cover","lock"}
def name(r):
    return r["attributes"].get("friendly_name") or r["entity_id"].split(".",1)[1].replace("_"," ").title()

def words(r):
    return " "+re.sub(r"[^a-z0-9]+"," ",(name(r)+" "+r["entity_id"]).lower())+" "

def classify(r):
    domain=r["entity_id"].split(".")[0]
    if domain not in ALLOWED: return None
    if domain in ("person","device_tracker"): return "People & Devices"
    text=words(r)
    if domain=="climate": return "Heat Pump"
    if domain=="binary_sensor" and "flume" in text and (
            " leak " in text or " high flow " in text or r["attributes"].get("device_class")=="moisture"):
        return None
    for group,patterns in RULES.items():
        if any(" "+p+" " in text for p in patterns): return group
    return {"media_player":"Media","climate":"Heat Pump","weather":"Weather"}.get(domain,"Other")

def alert(r):
    return r["state"]=="on" and r["entity_id"].startswith("binary_sensor.") and (
        r["attributes"].get("device_class")=="moisture" or any(k in words(r) for k in (" leak "," high flow ")))

def catalog(rows):
    result={key:[] for key in ("Lights on","People & Devices",*RULES,"Weather","Other")}
    for key,row in rows.items():
        room=classify(row)
        if not room: continue
        result[room].append(key)
        if key.startswith("light.") and row["state"]=="on": result["Lights on"].append(key)
    return {g:sorted(ids,key=lambda key:(name(rows[key]).casefold(),key)) for g,ids in result.items() if ids}

def demo():
    rows={}
    def add(domain,label,state,unit=""):
        key=domain+"."+label.lower().replace(" ","_")
        rows[key]=dict(entity_id=key,state=state,attributes=dict(friendly_name=label,unit_of_measurement=unit))
    for label in ["Family Room Main","Living Room Main","Dining Room Spot","Kitchen Main","Media Room Main","Guest Bedroom","Master Bedroom","Hallway Study","Office Pendant","Front Porch Wall"]:
        add("light",label,"on" if label in ("Media Room Main","Hallway Study","Front Porch Wall") else "off")
    add("switch","Office Fan","off")
    add("person","Resident","home")
    add("sensor","Printer Progress","68","%")
    add("sensor","Flume Flow","0.0","gal/min")
    add("binary_sensor","Flume Leak","off")
    add("sensor","EV Charger Status","Disconnected")
    add("sensor","Heat Pump Inside","65","°F")
    add("binary_sensor","PC Awake","on")
    add("media_player","Samsung TV","off")
    return rows

class Rooms:
    def __init__(self,app):
        self.app=app
        self.enabled=True
        self.room=None
        self.group=None
        self.key=None
        self.samples=demo()
        self.items={}
        self.rows={}

    def home(self):
        if self.app.page: return
        if self.enabled and self.room:
            self.room=None
        else:
            self.enabled=not self.enabled
        self.app.draw()

    def move(self,d):
        keys=self.items.get(self.room,[]) if self.room else list(self.items)
        old=self.key if self.room else self.group
        if not keys: return
        new=keys[(keys.index(old)+d)%len(keys)] if old in keys else keys[0]
        if self.room: self.key=new
        else: self.group=new
        self.app.draw()

    def toggleable(self):
        return (self.key or "").startswith(("light.","switch.")) and self.rows.get(self.key,{}).get("state") in ("on","off")

    def open(self,group):
        self.group=self.room=group
        self.key=None
        self.app.draw()

    def select(self,key):
        self.key=key
        self.app.draw()

    def activate(self):
        if not self.room:
            if self.group in self.items: self.open(self.group)
        elif self.toggleable() and not self.app.busy:
            if self.app.live: self.app.refresh((self.key,"toggle",{}))
            else:
                r=self.rows[self.key]
                r["state"]="off" if r["state"]=="on" else "on"
                self.app.draw()
        else: self.app.refresh()

    def draw(self):
        a=self.app
        t=a.text
        self.rows=a.rows if a.live else self.samples
        if not a.live or self.rows is not self.last:
            self.items=catalog(self.rows)
            self.last=self.rows
        if self.room not in self.items: self.room=None
        keys=self.items[self.room] if self.room else list(self.items)
        if self.group not in self.items: self.group=next(iter(self.items),None)
        if self.room and self.key not in keys: self.key=keys[0]
        current=self.key if self.room else self.group
        pos=keys.index(current) if keys else 0
        start=pos//5*5
        mint="#5DE6C4"
        dim="#AAC5CB"
        gold="#F5B463"
        t(16,108,"‹ Overview" if self.room else "Favorites ›",15,mint,114)
        a.targets.append((10,90,115,35,self.home))
        t(16,140,self.room or "Home overview",18,"white",222)
        if keys:
            t(284,140,f"‹  {pos+1} / {len(keys)}  ›",14,mint,115,True)
            for x,d in [(225,-1),(285,1)]:
                a.targets.append((x,121,60,38,lambda step=d:self.move(step)))
        else: t(20,222,"No matching entities",17,dim)
        for i,k in enumerate(keys[start:start+5]):
            y=161+50*i
            a.panel(15,y,330,44,k==current)
            if self.room:
                r=self.rows[k]
                value=(r["state"]+" "+(r["attributes"].get("unit_of_measurement") or "")).strip()
                t(26,y+21,name(r),14,"white",186)
                t(220,y+21,value,14,gold if alert(r) else mint if r["state"]!="off" else dim,115)
                fn=lambda item=k:self.select(item)
            else:
                states=[self.rows[e] for e in self.items[k]]
                lights=[r for r in states if r["entity_id"].startswith(("light.","switch."))]
                value=f"{len(states)} items" if len(states)>1 else "1 item"
                if lights: value=f"{sum(r['state']=='on' for r in lights)} on"
                if k=="People & Devices": value=f"{sum(r['state']=='home' for r in states)} home"
                t(26,y+21,k,15,"white",204)
                t(238,y+21,value,14,mint,82)
                t(323,y+20,"›",19,dim)
                fn=lambda item=k:self.open(item)
            a.targets.append((15,y,330,44,fn))
        t(180,431,"← →  Screens    ↑ ↓  Browse    H  "+("Back" if self.room else "Favorites"),14,dim,350,True)
        hint="Enter  •  Open section" if not self.room else ("Enter  •  Toggle selected device" if self.toggleable() else "Enter  •  Refresh")
        t(180,460,a.message or hint,14,mint,340,True)

    last=None
