"""Interactive Home Assistant setup. Nothing is saved to disk."""
import tkinter as tk
from tkinter import messagebox
from concurrent.futures import ThreadPoolExecutor
from urllib.parse import urlsplit
from preview import Dashboard, show

LAN = "http://homeassistant.local:8123"

def choices(states):
    return sorted(s["entity_id"] for s in states if s["entity_id"].startswith(
        ("light.", "switch.", "sensor.", "binary_sensor.", "climate.")))

def connect():
    root = tk.Tk()
    root.title("Pocket Control | Connect with search")
    root.configure(bg="#081B21", padx=23, pady=20)
    def label(text):
        widget=tk.Label(root,text=text,bg="#081B21",fg="#5DE6C4",font=("Segoe UI",11),justify="left")
        widget.pack(anchor="w",pady=5)
        return widget
    label("Home Assistant address")
    url=tk.Entry(root,width=50,font=("Segoe UI",11))
    url.insert(0,LAN)
    url.pack()
    label("Long-lived access token (kept in memory only)")
    token=tk.Entry(root,width=50,show="*",font=("Segoe UI",11),exportselection=False)
    token.pack()
    label("Create a token in Home Assistant under Profile → Security.\nUse HTTPS when available. The default LAN address uses HTTP.")
    status=label("")
    pool=ThreadPoolExecutor(1)
    selected=None
    def login():
        address=url.get().strip().rstrip("/")
        try:
            if address!=LAN and urlsplit(address).scheme!="https":
                raise ValueError("Use HTTPS or the confirmed local address.")
            client=Dashboard(["sensor.placeholder"],address,token.get().strip())
        except ValueError as error:
            status.config(text=str(error))
            return
        if address==LAN and not messagebox.askokcancel("Unencrypted connection",
            "HTTP sends your token and device data in clear text to "+LAN+
            ". Anyone able to intercept this traffic could use your token. Continue only on a trusted network.",default="cancel"):
            return
        token.delete(0,"end")
        button.config(state="disabled")
        url.config(state="disabled")
        status.config(text="Reading available devices…")
        job=pool.submit(client.request,"states")
        def poll():
            nonlocal selected
            if not job.done():
                root.after(100,poll)
                return
            try:
                ids=choices(job.result())
                if not ids: raise ValueError()
            except Exception as e:
                status.config(text="Check the token, address and available devices. "+(str(e) if str(e).startswith("HTTP ") else ""))
                button.config(state="normal")
                url.config(state="normal")
                return
            for child in root.winfo_children(): child.destroy()
            from picker import picker
            def start(chosen):
                nonlocal selected
                selected=Dashboard(chosen,address,client.token)
                selected.catalog={r['entity_id']:r for r in job.result()}
                root.destroy()
            from sections import groups
            auto=[ids[i] for section in groups(ids) for i in section[:4]]
            tk.Button(root,text="Open room overview  ?  Auto-pick favorites",command=lambda:start(auto),bg="#5DE6C4",pady=6).pack(fill="x")
            picker(root,job.result(),ids,start)
        poll()
    button=tk.Button(root,text="Load entities",command=login,bg="#5DE6C4",padx=12,pady=5)
    button.pack()
    token.focus_set()
    root.mainloop()
    pool.shutdown(wait=False)
    return selected

if __name__=="__main__":
    model=connect()
    if model: show(model)
