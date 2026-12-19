import tkinter as tk
from preview import Dashboard
from screens import Console
keys=[f"{domain}.item_{i}" for i in range(4) for domain in ("sensor","switch","light")]
root=tk.Tk()
root.withdraw()
app=Console(root,Dashboard(keys))
app.rooms.home()
seen=[]
for i in range(12):
    current=app.cursor[0]
    seen.append(current)
    group=i//4
    assert current in app.sections[group][app.offsets[group]:app.offsets[group]+2]
    app.move(1)
assert sorted(seen)==list(range(12))
assert app.cursor[0]==seen[0]
app.move(-1)
assert app.cursor[0]==seen[-1]
app.pool.shutdown()
root.destroy()
try:
    Dashboard(["light.a"+str(i) for i in range(5)])
except ValueError:
    print("12 slots, navigation and section limits passed")
else:
    raise AssertionError
