"""Run the tensor compiler's bounded shader variants on the available adapter."""
from array import array
from subprocess import check_output
from sys import argv
from wgpu.utils import get_default_device
from wgpu.utils.compute import compute_with_buffers

print("Tensor adapter", get_default_device().adapter.info)
for name, reference in (
    ("poly", lambda x, y: x*x+x*y+y*y),
    ("dx", lambda x, y: 2*x+y),
    ("dy", lambda x, y: x+2*y),
):
    shader = check_output([argv[1], name], text=True)
    for size in (1, 63, 64, 65, 65537):
        pairs = [(32767, 32767)] + [(i % 32768, (i*97+11) % 32768) for i in range(1, size)]
        packet = array("I", (x | (y << 16) for x, y in pairs))
        expected = array("I", (reference(x, y) for x, y in pairs))
        result = compute_with_buffers({0: packet}, {0: size*4}, shader, n=(size+63)//64)
        if bytes(result[0]) != expected.tobytes():
            raise AssertionError((name, size))
    print("PASS", name, "bounded WGSL including partial workgroups")
