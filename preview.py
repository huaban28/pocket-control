from sections import groups
"""Run with py -3 preview.py. Add --live https://HOST light.desk sensor.temp to connect."""
import argparse, getpass, json, re, tkinter as tk
from concurrent.futures import ThreadPoolExecutor
from http.client import HTTPSConnection, HTTPConnection
from urllib.parse import urlsplit

class Dashboard:
    def __init__(self, ids, url=None, token=None):
        if not 1 <= len(ids) <= 12 or any(len(g)>4 for g in groups(ids)) or not all(re.fullmatch(r"[a-z_]+\.[a-z0-9_]+", x) for x in ids):
            raise ValueError("Provide up to four IDs per section")
        self.ids, self.token = ids, token
        samples={"sensor.room_temp":"21 °C","sensor.humidity":"48%","sensor.co2":"546 ppm","sensor.outdoor":"14 °C"}
        self.demo=[samples.get(k,"On" if k in ("light.desk","switch.fan") else "Off") for k in ids]
        self.url = urlsplit(url) if url else None
        if url and (self.url.scheme not in ("http","https") or not self.url.hostname or
                    self.url.username or self.url.path.strip("/") or self.url.query or self.url.fragment or not token):
            raise ValueError("Use a Home Assistant origin and a nonempty token")

    def request(self, path, body=None):
        u = self.url
        conn = (HTTPSConnection if u.scheme == "https" else HTTPConnection)(u.hostname,u.port,timeout=5)
        try:
            conn.request("POST" if body else "GET", "/api/"+path,
                         json.dumps(body) if body else None,
                         {"Authorization":"Bearer "+self.token,"Content-Type":"application/json"})
            res = conn.getresponse()
            if res.status != 200:
                raise ValueError("HTTP "+str(res.status))
            return json.loads(res.read())
        finally:
            conn.close()

    def refresh(self, index=None):
        if index is not None:
            entity = self.ids[index]
            domain = entity.split(".")[0]
            if domain in ("light","switch"):
                if self.url:
                    self.request("services/"+domain+"/toggle", {"entity_id":entity})
                else:
                    self.demo[index] = "Off" if self.demo[index]=="On" else "On"
        if not self.url:
            return self.demo.copy()
        values = []
        for entity in self.ids:
            state = self.request("states/"+entity)
            values.append((state["state"]+" "+(state["attributes"].get("unit_of_measurement") or "")).strip())
        return values

from screens import show

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--live",nargs="+",metavar="URL_AND_ENTITIES")
    args=parser.parse_args()
    if args.live:
        url,*ids=args.live
        if url.lower().startswith("http:"):
            parser.error("Use HTTPS for live devices to protect the access token")
        show(Dashboard(ids,url,getpass.getpass("Home Assistant token (hidden): ")))
    else:
        show(Dashboard(["light.desk","light.kitchen","light.hall","switch.fan","switch.coffee","switch.outlet","sensor.room_temp","sensor.humidity","sensor.co2","sensor.outdoor"]))
