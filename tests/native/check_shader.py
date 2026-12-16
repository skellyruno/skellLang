"""Execute the emitted WGSL with wgpu-native, including a partial workgroup."""
from array import array
from pathlib import Path
import re
import sys

from wgpu.utils import get_default_device
from wgpu.utils.compute import compute_with_buffers

source = Path(sys.argv[1]).read_text(encoding="utf-8")
shaders = dict(re.findall(r"shaders\.set\('([a-zA-Z0-9_]+)', `([^`]+)`\);", source))
assert set(shaders) == {"square"}
print("WebGPU adapter", get_default_device().adapter.info)
for size in (1, 63, 64, 65, 65537):
    inputs = array("I", (i % 65536 for i in range(size)))
    expected = array("I", (x * x for x in inputs))
    result = compute_with_buffers({0: inputs}, {0: size * 4}, shaders["square"], n=(size + 63) // 64)
    assert bytes(result[0]) == expected.tobytes()
print("PASS: generated WGSL exact u32 square and partial workgroups")
if len(sys.argv)>2:
    batch = Path(sys.argv[2]).read_text(encoding="utf-8")
    word = re.search(r"shaders\.set\('scramble', `([^`]+)`\);",batch).group(1)
    inputs = array("I",range(65536))
    expected = array("I", ((x*65535)^(x+71) for x in inputs))
    result = compute_with_buffers({0: inputs}, {0: len(inputs)*4}, word, n=1024)
    assert bytes(result[0]) == expected.tobytes()
    print("PASS: 65536 GPU integer results")

# Validate both axes of partial workgroups and a non-multiple reduction.
import numpy as np
import statistics
import time

matrix = re.search(r"const matrixShader = `([^`]+)`;", source).group(1)
wide = re.search(r"const wideMatrixShader = `([^`]+)`;", source).group(1)
for m,k,n in [(1,1,1),(7,9,11),(16,8,24),(65,127,63),(65,11,67),(384,384,384)]:
    tile = 16 if min(m,n)>=64 else 8
    a = (np.arange(m*k, dtype=np.uint32) % 31).reshape(m,k)
    b = (np.arange(k*n, dtype=np.uint32) % 19).reshape(k,n)
    packet = np.concatenate((np.array([m,k,n],dtype=np.uint32), a.ravel(), b.ravel(), np.zeros(m*n,dtype=np.uint32)))
    reference = a @ b
    x,y = a.astype(np.float64), b.astype(np.float64)
    gpu, cpu, blas = [], [], []
    for _ in range(5):
        start = time.perf_counter()
        result = compute_with_buffers({0: packet}, {0: packet.nbytes}, wide if tile==16 else matrix,
                                      n=((n+tile-1)//tile)*((m+tile-1)//tile))
        gpu.append((time.perf_counter()-start)*1000)
        start = time.perf_counter()
        check = a @ b
        cpu.append((time.perf_counter()-start)*1000)
        start = time.perf_counter()
        fp = x @ y
        blas.append((time.perf_counter()-start)*1000)
        assert np.array_equal(fp,reference)
        actual = np.frombuffer(result[0],dtype=np.uint32)
        assert np.array_equal(actual[:-m*n],packet[:-m*n])
        assert np.array_equal(actual[-m*n:],reference.ravel()) and np.array_equal(check,reference)
    print(f"Tensor {m}x{k}x{n} WGSL incl setup {statistics.median(gpu):.4f} ms NumPy uint32 {statistics.median(cpu):.4f} ms NumPy f64 {statistics.median(blas):.4f} ms")
