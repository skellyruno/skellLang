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
