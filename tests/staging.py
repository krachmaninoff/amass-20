"""Exercise the modified upstream boot/OTA/store code with simulated flash."""
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from baseline import export, BUILD
from guard_store import stage
from check import build

with tempfile.TemporaryDirectory(dir=BUILD) as tmp:
    tree=Path(tmp)/'amass20-loader-stage'
    export(tree)
    stage(tree)
    source=(tree/'device/panel.c').read_text()
    if 'plat_store_save(' in source:
        raise SystemExit('Panel must not persist to shared storage')
    (tree/'panel.inc').write_text(source[:source.index('#define SETUP_IDLE_MS')])
    exe=build('stage-test',['-I'+str(tree),'-I'+str(tree/'include'),'-DPLAT_HOST',
                            '-Wno-unused-function','-Wno-unused-const-variable','tests/staging.c'])
    subprocess.run([exe],check=True)
