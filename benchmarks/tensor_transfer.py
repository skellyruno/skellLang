"""Profile the emitted tiled matrix WGSL and its packed transfer protocol on WebGPU.

Run with the compiler-generated SkellyComputeMath.mjs. Timings include dispatch,
queue write, readback and binary64 conversion. Pipeline and buffer creation,
validation and input packing are excluded. No simulated device timings.
"""
from pathlib import Path
import hashlib
import json
import random
import re
import statistics
import sys
import time

import numpy as np
import wgpu
from wgpu.utils import get_default_device


def run(path):
    source = Path(path).read_text(encoding="utf-8")
    code = re.search(r"const matrixShader = `([^`]+)`;", source).group(1)
    wide = re.search(r"const wideMatrixShader = `([^`]+)`;", source).group(1)
    dev = get_default_device()
    info = dev.adapter.info
    rng = random.Random(3701)
    np_rng = np.random.default_rng(3701)
    pipeline = dev.create_compute_pipeline(
        layout="auto", compute={"module": dev.create_shader_module(code=code), "entry_point": "main"})
    large = dev.create_compute_pipeline(
        layout="auto", compute={"module": dev.create_shader_module(code=wide), "entry_point": "main"})
    stats = {"wide_sha256": hashlib.sha256(wide.encode()).hexdigest(),"seed": 3701, "wgpu": wgpu.__version__, "numpy": np.__version__,
             "adapter": {k: info[k] for k in ("device", "description", "backend_type", "adapter_type")},
             "shader_sha256": hashlib.sha256(code.encode()).hexdigest(), "cases": []}
    for m,k,n in [(7,9,11), (127,511,65), (384,384,384), (32,4096,32), (768,16,768)]:
        a = np_rng.integers(0,31,(m,k),dtype=np.uint32)
        b = np_rng.integers(0,19,(k,n),dtype=np.uint32)
        expected = (a @ b).astype(np.float64).ravel()
        x,y = a.astype(np.float64), b.astype(np.float64)
        packet = np.concatenate(([m,k,n], a.ravel(), b.ravel(), np.zeros(m*n))).astype(np.uint32)
        size, out = packet.nbytes, m*n*4
        offset = size-out
        usage = wgpu.BufferUsage
        storage = dev.create_buffer(size=size, usage=usage.STORAGE|usage.COPY_DST|usage.COPY_SRC)
        staging = {mode: dev.create_buffer(size=length, usage=usage.COPY_DST|usage.MAP_READ)
                   for mode,length in (("full",size),("sliced",out))}
        group = dev.create_bind_group(layout=pipeline.get_bind_group_layout(0),
                                      entries=[{"binding":0,"resource":{"buffer":storage}}])
        wide_group = dev.create_bind_group(layout=large.get_bind_group_layout(0),
                                           entries=[{"binding":0,"resource":{"buffer":storage}}])
        def invoke(mode):
            if mode == "blas":
                return (x @ y).ravel()
            sliced = mode != "full"
            tile = 16 if mode == "adaptive" and min(m,n)>=64 else 8
            buf = staging["sliced" if sliced else "full"]
            dev.queue.write_buffer(storage, 0, packet[:offset//4] if sliced else packet)
            enc = dev.create_command_encoder()
            compute = enc.begin_compute_pass()
            compute.set_pipeline(large if tile==16 else pipeline)
            compute.set_bind_group(0,wide_group if tile==16 else group)
            compute.dispatch_workgroups(((m+tile-1)//tile)*((n+tile-1)//tile))
            compute.end()
            enc.copy_buffer_to_buffer(storage, offset if sliced else 0, buf, 0, buf.size)
            dev.queue.submit([enc.finish()])
            buf.map_sync(wgpu.MapMode.READ)
            try:
                return np.frombuffer(buf.read_mapped(copy=False), dtype=np.uint32,
                                     offset=0 if sliced else offset).astype(np.float64)
            finally:
                buf.unmap()
        rounds = []
        for i in range(14):
            modes = ["full","sliced","adaptive","blas"]
            rng.shuffle(modes)
            elapsed = {}
            for mode in modes:
                start = time.perf_counter_ns()
                result = invoke(mode)
                elapsed[mode] = time.perf_counter_ns()-start
                if not np.array_equal(result,expected):
                    raise AssertionError((mode,m,k,n))
            if i>=3:
                rounds.append({"order":modes,"ns":elapsed})
        stats["cases"].append({"shape":[m,k,n],"full_transfer_bytes":size*2,
                               "sliced_transfer_bytes":size,"readback_bytes":out,
                               "median_ns":{key:statistics.median(r["ns"][key] for r in rounds)
                                            for key in modes},"raw":rounds})
        for buf in [storage,*staging.values()]:
            buf.destroy()
    print(json.dumps(stats, separators=(",",":")))


if __name__ == "__main__":
    run(sys.argv[1])
