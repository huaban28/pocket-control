from pathlib import Path
import subprocess, tempfile
with tempfile.TemporaryDirectory() as tmp:
    for test in Path("tests").glob("test_*.c"):
        name=test.stem[5:]
        exe=Path(tmp)/(name+".exe")
        extra=["src/main/ha_dashboard_model.c"] if name=="ha_config" else []
        subprocess.run(["../pocket-tools/ziglang/zig.exe","cc","-Isrc/main",test,"src/main/"+name+".c",*extra,"-o",exe],check=True)
        subprocess.run([exe],check=True)
        print(name,"passed",flush=True)
