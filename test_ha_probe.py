from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess
s=Path("src/main/home_assistant_app.c").read_text()
code="""#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include "cJSON.h"
"""+s[s.index("static bool provider_metadata_matches"):s.index("// This preflight")]+"""
int main(void){
 char data[4096]={0};
 fread(data,1,sizeof(data)-1,stdin);
 return provider_metadata_matches(data) ? 0 : 1;
}
"""
with TemporaryDirectory() as temp:
    c=Path(temp)/'probe.c'
    exe=c.with_suffix('.exe')
    c.write_text(code)
    lib=Path('../idf553/components/json/cJSON')
    subprocess.run(['../pocket-tools/ziglang/zig.exe','cc','-I'+str(lib),c,lib/'cJSON.c','-o',exe],check=True)
    for b in [b'401: Unauthorized',b'<html>Login</html>',b'{}',b'{"providers":[{"type":"other"}]}']:
        assert subprocess.run([exe],input=b).returncode==1
    subprocess.run([exe],input=b'[{"type":"homeassistant"}]',check=True)
    print("Native provider check passed using offline fixtures.")
