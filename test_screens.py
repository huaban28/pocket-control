import tkinter as tk
from tkinter import ttk
from screens import Console, fetch
from preview import Dashboard
root=tk.Tk()
root.withdraw()
app=Console(root,Dashboard(["light.desk","switch.fan","sensor.temp","sensor.humidity"]))
app.rooms.home()
app.activate()
assert app.model.demo[0]=="Off"
for page in range(5):
    assert app.page==page
    if page==3:
        app.move(1)
        app.activate()
        assert app.volume==41
        app.move(2)
        app.activate()
        assert app.muted
    app.turn(1)
assert app.page==0
calls=[]
def fake(path, body=None):
    calls.append((path,body))
    return [{"entity_id":k,"state":"42","attributes":{}} for k in
            ["sensor.cpu","weather.local","media_player.tv","light.desk"]]
app.model.request=fake
app.live=True
app.rows=fetch(app.model)
def sync(action=None):
    app.rows=fetch(app.model,action)
app.refresh=sync
app.activate()
assert calls[-2]==("services/light/toggle",{"entity_id":"light.desk"})
for page in range(1,5):
    app.turn(1)
    app.setup()
    win=next(w for w in root.winfo_children() if isinstance(w,tk.Toplevel))
    for widget in win.winfo_children():
        if isinstance(widget,ttk.Combobox): widget.current(0)
        if isinstance(widget,ttk.Button): widget.invoke()
    assert app.links[page]
    app.draw()
    if page==3:
        app.activate()
        assert calls[-2]==("services/media_player/volume_mute",{"entity_id":"media_player.tv","is_volume_muted":True})
app.pool.shutdown()
root.destroy()
print("Five pages, demo controls, mapping, light and TV commands passed")
