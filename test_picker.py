from picker import *
from connect import choices
rows=[dict(entity_id="light.desk_"+str(i),state="on",attributes={"friendly_name":"Office "+str(i)}) for i in range(6)]
rows.append(dict(entity_id="sensor.room_temp",state="unavailable"))
assert list(matches(rows,"desk office 2","Lights",True))==["light.desk_2"]
assert not list(matches(rows,"","Sensors",True))
assert list(matches(rows,"room temp","Sensors",False))==["sensor.room_temp"]
root=tk.Tk()
root.withdraw()
picked=[]
toggle=picker(root,rows,choices(rows),picked.extend)
root.update()
def widgets(w):
    for c in w.winfo_children():
        yield c
        yield from widgets(c)
items=list(widgets(root))
tree=next(x for x in items if isinstance(x,ttk.Treeview))
entry=next(x for x in items if type(x)==ttk.Entry)
for key in tree.get_children():
    toggle(key)
entry.insert(0,"missing")
assert not tree.get_children()
next(x for x in items if type(x)==tk.Button).invoke()
assert picked==["light.desk_"+str(i) for i in range(4)],picked
root.destroy()
print("Picker passed")
