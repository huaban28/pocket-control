import tkinter as tk
from screens import Console
from rooms import demo, catalog
from preview import Dashboard
root=tk.Tk()
root.withdraw()
app=Console(root,Dashboard(["light.desk"]))
browser=app.rooms
assert "Water alerts" not in browser.items
assert len(browser.items["Lights on"])==3
for group in list(browser.items):
    browser.open(group)
    app.move(1)
    browser.home()
assert browser.room is None
calls=[]
app.live=True
app.rows=demo()
app.rows["binary_sensor.flume_leak"]["state"]="on"
assert "Water alerts" not in catalog(app.rows)
assert "binary_sensor.flume_leak" not in catalog(app.rows)["Water · Flume"]
app.rows["binary_sensor.basement_leak"]=dict(entity_id="binary_sensor.basement_leak",state="on",attributes={})
app.refresh=lambda action=None:calls.append(action)
app.draw()
assert "Water alerts" not in browser.items
assert "binary_sensor.basement_leak" in browser.items["Other"]
browser.open("Other")
app.activate()
assert calls==[None]
calls.clear()
browser.home()
app.activate()
assert not calls
browser.open("Family Room")
assert not calls
app.activate()
assert calls==[("light.family_room_main","toggle",{})]
browser.home()
browser.home()
assert not browser.enabled
browser.home()
assert browser.enabled
app.pool.shutdown()
root.destroy()
print("Room grouping, alerts, navigation and command tests passed")
