from pathlib import Path
import tempfile,subprocess
s=Path('src/main/phone_dashboard.inc').read_text()
logic=s[s.index('static bool wifi_due'):s.index('static unsigned received_epoch')]
with tempfile.TemporaryDirectory() as tmp:
    c=Path(tmp)/'timeout.c'
    c.write_text('#include <stdbool.h>\n#include <stdint.h>\n#include <assert.h>\n'+logic+'''
int main(void){
    assert(!wifi_due(100000,0,8000));
    assert(!wifi_due(8099,100,8000));
    assert(wifi_due(8100,100,8000));
    assert(!wifi_due(8101,0,8000));
    assert(wifi_due(7900,UINT32_MAX-99,8000));
}''')
    exe=c.with_suffix('.exe')
    subprocess.run(['../pocket-tools/ziglang/zig.exe','cc',c,'-o',exe],check=True)
    subprocess.run([exe],check=True)
    print('Initial pairing, disconnect grace, reconnect, timeout and tick rollover passed')
