"""Builds tests/probe.cpp and runs its parts side by side.   python tools/run_probe.py [--no-build]"""
import os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
root = Path(__file__).resolve().parents[1]; os.chdir(root)
sdk = Path(os.environ.get("MPC_SDK", root.parents[1])).resolve(); sys.path.insert(0, str(sdk / "tools"))
from build import find_zig
exe = root / "build" / ("probe" + (".exe" if os.name == "nt" else ""))
(root / "build/demo").mkdir(parents=True, exist_ok=True)
if "--no-build" not in sys.argv:
    subprocess.check_call([*find_zig(), "c++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-I" + str(sdk / "framework"), "-o", str(exe), "tests/probe.cpp"])
jobs = [["pitch"], ["null"], ["fuzz"]] + [["programs", str(k), "15"] for k in range(0, 60, 15)]
def one(j):
    r = subprocess.run([str(exe), *j], stdout=subprocess.PIPE, stderr=subprocess.STDOUT); return r.returncode, r.stdout.decode(errors="replace")
bad = 0
with ThreadPoolExecutor(4) as pool:
    for code, text in pool.map(one, jobs): print(text, end=""); bad |= code != 0
sys.exit(1 if bad else 0)
