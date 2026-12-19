from preview import Dashboard, show, tk
from http.server import BaseHTTPRequestHandler, HTTPServer
import threading, json
calls=[]
class Mock(BaseHTTPRequestHandler):
    def do_GET(self):
        assert self.headers["Authorization"]=="Bearer sample"
        calls.append(self.path)
        self.send_response(200)
        self.end_headers()
        self.wfile.write(b'{"state":"22","attributes":{"unit_of_measurement":"C"}}')
    def do_POST(self):
        assert json.loads(self.rfile.read(int(self.headers["Content-Length"])))=={"entity_id":"light.desk"}
        self.do_GET()
server=HTTPServer(("127.0.0.1",0),Mock)
threading.Thread(target=server.serve_forever,daemon=True).start()
ids=["light.desk","sensor.room"]
d=Dashboard(ids,"http://127.0.0.1:"+str(server.server_port),"sample")
assert d.refresh(0)==["22 C","22 C"]
d.refresh(1)
assert calls==["/api/services/light/toggle"]+["/api/states/light.desk","/api/states/sensor.room"]*2
server.shutdown()
server.server_close()
demo=Dashboard(ids)
assert demo.refresh(0)[0]=="Off"
def check(root):
    root.withdraw()
    root.after(300,root.destroy)
    root.update()
    original(root)
original=tk.Tk.mainloop
tk.Tk.mainloop=check
show(demo)
print("Mock API, demo and hidden UI startup passed")
