Import("env")
from pathlib import Path
import subprocess
import sys

project = Path(env.subst("$PROJECT_DIR")).resolve()
root = project.parents[1]
script = root / "scripts" / "embed_station_assets.py"
subprocess.check_call([sys.executable, str(script)])
