"""Compare identical inventory fields on a locally owned PE fixture.

Does not execute the input. Run from repository root with PYTHONPATH=.
"""
import argparse
import json
import platform
import statistics
import tempfile
import time
from pathlib import Path
from skelllang.analysis_evidence import inspect
from skelllang.decompiler_inventory import identify, PE, read_snapshot


def run(path):
    raw = read_snapshot(path)
    with tempfile.TemporaryDirectory() as tmp:
        target = Path(tmp)/'synthetic-overlay.exe'
        target.write_bytes(raw + bytes(16*1024*1024))
        def old():
            i = identify(target)
            b = PE(target).inventory()
            assert (i['bytes'],i['sha256']) == (b['bytes'],b['sha256'])
            return (i['sha256'],i['bytes'],len(b['sections']),sum(s['executable'] for s in b['sections']),sum(s['file_size'] for s in b['sections'] if s['executable']))
        def new():
            a = inspect(target)
            m = a['metadata']
            return (a['sha256'],a['bytes'],m['section_count'],m['executable_section_count'],m['executable_file_bytes'])
        expected = old()
        assert expected == new()
        times = {'r2_composition':[], 'r3_single_snapshot':[]}
        cpu = {k:[] for k in times}
        for i in range(21):
            order = [('r2_composition',old),('r3_single_snapshot',new)]
            for key, fn in (order if i%2==0 else reversed(order)):
                t = time.perf_counter_ns()
                c = time.process_time_ns()
                value = fn()
                cpu[key].append((time.process_time_ns()-c)/1e6)
                times[key].append((time.perf_counter_ns()-t)/1e6)
                assert expected == value
        return {'bytes':target.stat().st_size,'python':platform.python_version(),'runs':21,
                'wall_ms':times,'cpu_ms':cpu,'median_wall_ms':{k:statistics.median(v) for k,v in times.items()},
                'median_cpu_ms':{k:statistics.median(v) for k,v in cpu.items()},
                'scope':'same five inventory fields; warm local cache; not decompilation throughput'}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('owned_pe', type=Path)
    args = parser.parse_args()
    print(json.dumps(run(args.owned_pe), indent=2))
