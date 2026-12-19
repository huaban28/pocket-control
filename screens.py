from rooms import Rooms
from sections import GROUPS, groups
"""Five-page Pocket Control desktop UI."""
import tkinter as tk
from tkinter import ttk, font
from datetime import datetime
from concurrent.futures import ThreadPoolExecutor

PAGES = ["Home","Printer","NAS","TV","Clock"]
FIELDS = [(), ("Progress (%)","Time left","Nozzle","Bed"), ("CPU (%)","Memory (%)","Storage (%)"),
          ("Media player",), ("Weather",)]
DOMAINS = ["","sensor.","sensor.","media_player.","weather."]
COMMANDS = [("Volume −","volume_down"),("Volume +","volume_up"),
            ("Play / pause","media_play_pause"),("Mute","volume_mute")]
BG, PANEL, MINT, DIM, GOLD = "#081B21","#102E36","#5DE6C4","#AAC5CB","#F5B463"

def format_value(row):
    return (str(row["state"])+" "+(row["attributes"].get("unit_of_measurement") or "")).strip()

def fetch(model, action=None):
    if action:
        entity, service, extra = action
        model.request("services/"+entity.split(".")[0]+"/"+service,dict(entity_id=entity,**extra))
    return {r["entity_id"]:r for r in model.request("states")}

class Console:
    def __init__(self,root,model):
        self.root,self.model=root,model
        self.live=bool(model.url)
        root.title("Pocket Control | Room overview")
        root.resizable(False,False)
        self.canvas=tk.Canvas(root,width=360,height=480,bg=BG,highlightthickness=0)
        self.canvas.pack()
        self.page=0
        self.rooms=Rooms(self)
        root.bind("h",lambda e:self.rooms.home())
        root.bind("<Escape>",lambda e:self.rooms.home() if self.rooms.room else None)
        self.cursor=[0]*5
        self.sections=groups(model.ids)
        self.order=sum(self.sections,[])
        self.cursor[0]=self.order[0]
        self.offsets=[0]*3
        self.rows=getattr(model,"catalog",{})
        self.links=[model.ids]+[[] for _ in range(4)]
        self.pool=ThreadPoolExecutor(1)
        self.busy=False
        self.message=""
        self.volume,self.muted,self.playing=36,False,True
        self.fonts={}
        self.canvas.bind("<Button-1>",self.click)
        for key,step in [("Left",-1),("Right",1)]:
            root.bind("<"+key+">",lambda e,d=step:self.turn(d))
        for key,step in [("Up",-1),("Down",1)]:
            root.bind("<"+key+">",lambda e,d=step:self.move(d))
        root.bind("<Return>",lambda e:self.activate())
        root.bind("r",lambda e:self.refresh())
        root.bind("s",lambda e:self.setup())
        self.tick()
        self.draw_clock()

    def login(self):
        import sys, subprocess
        from pathlib import Path
        subprocess.Popen([sys.executable, str(Path(__file__).with_name("connect.py"))])

    def tick(self):
        self.refresh()
        self.root.after(30000,self.tick)

    def draw_clock(self):
        if self.page==4: self.draw()
        self.root.after(1000,self.draw_clock)

    def refresh(self,action=None):
        if self.busy: return
        if not self.live:
            self.draw()
            return
        self.busy=True
        self.message="Updating…"
        self.draw()
        job=self.pool.submit(fetch,self.model,action)
        def poll():
            if not job.done():
                self.root.after(100,poll)
                return
            self.busy=False
            try:
                self.rows=job.result()
                self.message=""
            except Exception as exc:
                self.rows={}
                self.message=str(exc) if str(exc).startswith("HTTP ") else "Request failed • R to retry"
            self.draw()
        self.root.after(100,poll)

    def turn(self,d):
        self.page=(self.page+d)%5
        self.draw()

    def move(self,d):
        if self.page==0 and self.rooms.enabled: return self.rooms.move(d)
        p=self.page
        if p==0:
            self.select_home(self.order[(self.order.index(self.cursor[0])+d)%len(self.order)])
        elif p==3:
            self.cursor[p]=(self.cursor[p]+d)%4
            self.draw()
        else: self.turn(d)

    def select_home(self,i):
        self.cursor[0]=i
        for group,indices in enumerate(self.sections):
            if i in indices:
                self.offsets[group]=indices.index(i)//2*2
        self.draw()

    def overview(self,rows,vals):
        for g,indices in enumerate(self.sections):
            y=121+97*g
            accent=(GOLD,MINT,"#A7C5FF")[g]
            self.text(16,y+12,GROUPS[g],15,accent)
            offset=self.offsets[g]
            if g<2:
                active=sum(vals[i].lower()=="on" for i in indices)
                self.text(108,y+13,f"{active} on" if all(vals[i]!="?" for i in indices) else "?",12,DIM)
            if len(indices)>2:
                self.text(285,y+12,f"{offset+1}?{min(offset+2,len(indices))} / {len(indices)}   ?",14,accent,104,True)
                self.targets.append((225,y,120,25,lambda i=indices[0 if offset else 2]:self.select_home(i)))
            if not indices:
                self.text(18,y+54,"No favorites selected",14,DIM)
            for col,i in enumerate(indices[offset:offset+2]):
                x=15+171*col
                key=self.model.ids[i]
                title=rows[i].get("attributes",{}).get("friendly_name") or key.split(".")[1].replace("_"," ").title()
                self.panel(x,y+27,159,61,i==self.cursor[0])
                self.text(x+10,y+43,title,14,"white",138)
                val=vals[i]
                if g<2 and val.lower() in ("on","off"):
                    on=val.lower()=="on"
                    self.text(x+10,y+69,val.title(),17,accent if on else DIM)
                    self.canvas.create_line(x+117,y+69,x+139,y+69,width=17,capstyle="round",fill=accent if on else "#44616A")
                    cx=x+(139 if on else 117)
                    self.canvas.create_oval(cx-6,y+63,cx+6,y+75,fill=BG if on else "white",outline="")
                else:
                    self.text(x+10,y+69,val,18,accent,138)
                self.targets.append((x,y+27,159,61,lambda index=i:self.select_home(index)))

    def activate(self):
        if self.page==0 and self.rooms.enabled: return self.rooms.activate()
        p=self.page
        i=self.cursor[p]
        if self.busy: return
        if self.live and not self.links[p]:
            self.setup()
            return
        if p==0:
            entity=self.model.ids[i]
            if entity.startswith(("light.","switch.")):
                if self.live: self.refresh((entity,"toggle",{}))
                else: self.model.refresh(i)
            else: self.refresh()
        elif p==3:
            if self.live:
                entity=self.links[p][0]
                attrs=self.rows.get(entity,{}).get("attributes",{})
                extra={"is_volume_muted":not attrs.get("is_volume_muted",False)} if i==3 else {}
                self.refresh((entity,COMMANDS[i][1],extra))
            elif i<2: self.volume=max(0,min(100,self.volume+(-5 if i==0 else 5)))
            elif i==2: self.playing=not self.playing
            else: self.muted=not self.muted
        else: self.refresh()
        self.draw()

    def setup(self):
        p=self.page
        if not self.live or not p: return
        dialog=tk.Toplevel(self.root)
        dialog.title("Map "+PAGES[p]+" • Home Assistant")
        dialog.transient(self.root)
        dialog.grab_set()
        ids=sorted(k for k in self.rows if k.startswith(DOMAINS[p]))
        ttk.Label(dialog,text="Type to filter, then open the list. Leave unused fields blank." if ids else
                  "No matching entities found. Check Home Assistant and refresh.").pack(padx=14,pady=10)
        boxes=[]
        for i,title in enumerate(FIELDS[p]):
            ttk.Label(dialog,text=title).pack(anchor="w",padx=14)
            box=ttk.Combobox(dialog,width=53,values=ids)
            box.pack(padx=14,pady=(2,8))
            if self.links[p]: box.set(self.links[p][i])
            def filter_ids(b=box):
                words=b.get().lower().replace("_"," ").split()
                b["values"]=[k for k in ids if all(w in k.replace("_"," ") for w in words)]
            box.configure(postcommand=filter_ids)
            boxes.append(box)
        note=ttk.Label(dialog,text="Selections last until you close the simulator.")
        note.pack()
        def save():
            values=[b.get().strip() for b in boxes]
            if any(v and v not in ids for v in values):
                note.config(text="Choose matching IDs from the lists.")
                return
            self.links[p]=values if any(values) else []
            dialog.destroy()
            self.draw()
        ttk.Button(dialog,text="Apply",command=save).pack(pady=10)

    def click(self,event):
        for x,y,w,h,fn in reversed(self.targets):
            if x<=event.x<x+w and y<=event.y<y+h:
                fn()
                break

    def text(self,x,y,value,size=11,color="white",width=322,center=False):
        f=self.fonts.setdefault(size,None)
        if not f:
            f=self.fonts[size]=font.Font(root=self.root,family="Segoe UI",size=-size,weight="bold")
        value=str(value)
        if f.measure(value)>width:
            while value and f.measure(value+"…")>width: value=value[:-1]
            value+="…"
        self.canvas.create_text(x,y,text=value,fill=color,font=f,anchor="center" if center else "w")

    def panel(self,x,y,w,h,selected=False):
        self.canvas.create_rectangle(x,y,x+w,y+h,fill=PANEL,outline=MINT if selected else "#33565B",width=2)

    def bar(self,y,value,width=286):
        self.canvas.create_rectangle(36,y,36+width,y+8,fill="#33565B",outline="")
        try: fraction=float(str(value).split("%")[0])/100
        except ValueError: return
        self.canvas.create_rectangle(36,y,36+width*min(1,max(0,fraction)),y+8,fill=MINT,outline="")

    def draw(self):
        c=self.canvas
        c.delete("all")
        self.targets=[]
        p=self.page
        t=self.text
        t(17,28,"Pocket Control",21)
        t(309,29,"LIVE" if self.live and not self.message else ("HA" if self.live else "DEMO"),13,MINT,80,True)
        for i,title in enumerate(PAGES):
            x=10+68*i
            if i==p: c.create_rectangle(x,54,x+66,86,fill=MINT,outline="")
            t(x+33,70,title,14,BG if i==p else DIM,65,True)
            self.targets.append((x,52,68,38,lambda n=i:self.turn(n-self.page)))
        keys=self.links[p]
        rows=[self.rows.get(k,{}) for k in keys]
        vals=[format_value(r) if r else "—" for r in rows]
        attrs=rows[0].get("attributes",{}) if rows else {}
        status=self.message or ("Home Assistant" if self.live else "Sample data")
        if self.live and p:
            t(298,109,"Map • S",14,MINT,91,True)
            self.targets.append((250,90,100,38,self.setup))
        if not self.live:
            t(298,109,"Connect",14,MINT,91,True)
            self.targets.append((250,90,100,38,self.login))
        if p==0:
            if self.rooms.enabled: return self.rooms.draw()
            t(17,108,"? Overview   H",14,MINT,124)
            self.targets.append((10,90,130,34,self.rooms.home))
            t(145,108,self.message,12,GOLD,171)
        else: t(17,109,status,13,DIM,225)
        if self.live and not keys and p!=4:
            self.panel(15,144,330,220)
            t(180,218,"Choose "+PAGES[p]+" entities",20,"white",315,True)
            t(180,260,"Click here or press S",16,MINT,315,True)
            self.targets.append((15,144,330,220,self.setup))
        elif p==0:
            self.overview(rows,vals if self.live else self.model.demo)
        elif p==3:
            if self.live:
                vol=attrs.get("volume_level")
                volume=round(vol*100) if isinstance(vol,(float,int)) else "—"
                muted=attrs.get("is_volume_muted")
                title=attrs.get("friendly_name",keys[0])
                state=vals[0]
            else:
                volume,muted,title=self.volume,self.muted,"Living room TV"
                state="Playing" if self.playing else "Paused"
            t(18,145,title,19,"white",315)
            t(18,177,state+"   •   "+("Muted" if muted else f"Volume {volume}%"),16,MINT)
            for i in range(4):
                x,y=15+171*(i%2),205+104*(i//2)
                self.panel(x,y,159,95,self.cursor[p]==i)
                label="Unmute" if i==3 and muted else COMMANDS[i][0]
                t(x+80,y+47,label,18,MINT,149,True)
                def pick(index=i):
                    self.cursor[3]=index
                    self.draw()
                self.targets.append((x,y,159,95,pick))
        elif p==1:
            progress,left,nozzle,bed=vals if self.live else ("68%","42 min","210 °C","60 °C")
            self.panel(15,131,330,160)
            t(35,157,"PRINT PROGRESS",13,GOLD)
            t(35,201,progress,34,MINT)
            self.bar(231,progress)
            t(35,263,"Time left   "+left,17,"white",284)
            for i,(title,val) in enumerate([("NOZZLE",nozzle),("BED",bed)]):
                x=15+i*171
                self.panel(x,304,159,96)
                t(x+15,330,title,13,GOLD)
                t(x+15,370,val,22,MINT,135)
        elif p==2:
            for i,(key,val) in enumerate(zip(["CPU","Memory","Storage"],vals if self.live else ["24%","53%","71%"])):
                y=130+94*i
                self.panel(15,y,330,83)
                t(35,y+28,key,17)
                t(212,y+28,val,21,MINT,110)
                self.bar(y+54,val)
        else:
            now=datetime.now()
            t(180,165,now.strftime("%A, %B %d"),19,DIM,325,True)
            t(180,229,now.strftime("%H:%M:%S"),52,"white",330,True)
            self.panel(15,294,330,105)
            t(34,319,"WEATHER" if self.live else "SAMPLE WEATHER",13,GOLD)
            weather="Partly cloudy   18 °C"
            if self.live:
                weather=(vals[0].replace("-"," ").title()+"   "+str(attrs.get("temperature",""))+
                         attrs.get("temperature_unit","")) if keys else "Press S to choose weather"
            t(34,363,weather,20,MINT,291)
        t(180,433,"← →  Screens       ↑ ↓  Select       R  Refresh",14,DIM,350,True)
        t(180,461,("Enter  •  TV command" if p==3 else "Enter  •  Toggle light or switch") if p in (0,3)
          else ("S  •  Map entities" if self.live else "Demo  •  No devices connected"),14,MINT,342,True)

def show(model):
    root=tk.Tk()
    app=Console(root,model)
    try: root.mainloop()
    finally: app.pool.shutdown(wait=False,cancel_futures=True)
