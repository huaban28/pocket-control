from sections import GROUPS, section, groups
import tkinter as tk
from tkinter import ttk

TYPES = {"All": "", "Lights": "light.", "Switches": "switch.", "Sensors": "sensor.",
         "Binary sensors": "binary_sensor.", "Climate": "climate."}

def name(row):
    return row.get("attributes", {}).get("friendly_name") or row["entity_id"]

def matches(rows, query, group, online):
    words = query.lower().replace("_", " ").split()
    for row in rows:
        key = row["entity_id"]
        if not key.startswith(TYPES[group]):
            continue
        if online and row.get("state") in ("unknown", "unavailable"):
            continue
        text = (name(row)+" "+key).lower().replace("_", " ")
        if all(word in text for word in words):
            yield key

def picker(root, states, ids, submit):
    data = {s["entity_id"]: s for s in states}
    rows = sorted((data[i] for i in ids), key=lambda row: (
        not row["entity_id"].startswith(("light.", "switch.")), name(row).casefold()))
    chosen = []
    root.title("Pocket Control | Choose devices")
    bg = "#081B21"
    def line(text):
        w = tk.Label(root, text=text, bg=bg, fg="#5DE6C4", font=("Segoe UI",11,"bold"))
        w.pack(anchor="w", pady=5)
        return w
    line("Search by room, device name or entity ID")
    tools = ttk.Frame(root)
    tools.pack(fill="x")
    query, group, online = tk.StringVar(), tk.StringVar(value="All"), tk.BooleanVar(value=True)
    entry = ttk.Entry(tools, textvariable=query, width=32)
    entry.pack(side="left", fill="x", expand=True, ipady=4)
    ttk.Combobox(tools, textvariable=group, values=list(TYPES), state="readonly", width=15).pack(side="left", padx=6)
    ttk.Checkbutton(tools, text="Available only", variable=online).pack(side="left")
    count = line("")
    body = ttk.Frame(root)
    body.pack(fill="both", expand=True)
    table = ttk.Treeview(body, columns=("name","state","id"), show="headings", height=13, selectmode="browse")
    for col, title, width in zip(table["columns"], ["Device","State","Entity ID"],[240,110,300]):
        table.heading(col,text=title)
        table.column(col,width=width)
    scroll = ttk.Scrollbar(body, command=table.yview)
    table.configure(yscrollcommand=scroll.set)
    scroll.pack(side="right",fill="y")
    table.pack(fill="both",expand=True)
    table.tag_configure("picked",background="#BEF4E6",foreground="#081B21")
    summary = line("")
    tray = tk.Frame(root,bg=bg)
    tray.pack(fill="x")
    launch = tk.Button(root,text="Open live dashboard",bg="#5DE6C4",pady=6,
                       command=lambda: submit(chosen.copy()))
    launch.pack(pady=8)
    def mark(key):
        row = data[key]
        value = row.get("state","") + " " + (row.get("attributes",{}).get("unit_of_measurement") or "")
        table.item(key,values=(("✓ " if key in chosen else "")+name(row), value,key),
                   tags=("picked",) if key in chosen else ())
    def redraw(*args):
        table.delete(*table.get_children())
        for key in matches(rows,query.get(),group.get(),online.get()):
            table.insert("", "end", iid=key)
            mark(key)
        n=len(table.get_children())
        count.config(text=f"{n} matches  •  Click a row to add or remove" if n else "No matches. Clear search or change the filters.")
    def update():
        for child in tray.winfo_children():
            child.destroy()
        counts=groups(chosen)
        for g,indices in enumerate(counts):
            for col,i in enumerate(indices):
                key=chosen[i]
                ttk.Button(tray,text="?  "+name(data[key])[:16],command=lambda k=key: toggle(k)).grid(row=g,column=col,sticky="ew")
        summary.config(text="     ".join(f"{title}  {len(indices)}/4" for title,indices in zip(GROUPS,counts)))
        launch.config(state="normal" if chosen else "disabled")
    def toggle(key):
        if not key: return
        if key in chosen: chosen.remove(key)
        elif len(groups(chosen)[section(key)])<4: chosen.append(key)
        else:
            summary.config(text=GROUPS[section(key)]+" is full. Remove a pick in this section first.")
            return
        if table.exists(key): mark(key)
        update()
    table.bind("<ButtonRelease-1>", lambda e: toggle(table.identify_row(e.y)))
    table.bind("<space>", lambda e: toggle(table.focus()))
    for var in (query,group,online): var.trace_add("write",redraw)
    redraw()
    update()
    entry.focus_set()
    return toggle
