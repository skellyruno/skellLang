"""Build the frozen native challenge from a Visual Studio x64 developer prompt."""
import json
import subprocess
import sys
from pathlib import Path
from benchmarks.adic_orbit import AdicOrbit
from benchmarks.periodic_orbit import PeriodicOrbit

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / 'tests/native'))
from orbit_cases import native

cfg = json.loads(Path(__file__).with_name('geometric_challenge.json').read_text())
expr = cfg['benchmark']
assert expr == ['5*x+y', '-y']
out = Path(sys.argv[2]).resolve()
out.mkdir(exist_ok=True)
orbit = PeriodicOrbit(expr, geometric=True)
objects = []
for label, source in [('prior', AdicOrbit(expr).emit(True)),
                      ('scalar', orbit.emit()), ('table', orbit.emit(True))]:
    src = out / (label+'.skell')
    src.write_text(source.replace('jump', label))
    ll = src.with_suffix('.ll')
    subprocess.run([sys.argv[1], 'compile', src, ll], check=True)
    obj = src.with_suffix('.obj')
    native(ll, obj)
    objects.append(obj)
subprocess.run(['cl', '/nologo', '/O2', '/fp:strict', '/std:c++17', '/EHsc',
                Path(__file__).with_suffix('.cpp'), *objects, '/Fe:challenge.exe'], cwd=out, check=True)
