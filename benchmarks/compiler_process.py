"""Warm filesystem, fresh process per sample. Windows working set includes executable pages."""
import csv
import ctypes as ct
import random
import subprocess
import sys
import tempfile
import time
from pathlib import Path


class Memory(ct.Structure):
    _fields_ = [('cb', ct.c_uint32), ('faults', ct.c_uint32),
                ('peak', ct.c_size_t), ('rest', ct.c_size_t * 7)]


def sample(command):
    start = time.perf_counter_ns()
    with subprocess.Popen(command,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL) as p:
        if p.wait(timeout=30):
            raise RuntimeError('compiler failed')
        elapsed = time.perf_counter_ns() - start
        mem = Memory()
        mem.cb = ct.sizeof(mem)
        if not ct.windll.psapi.GetProcessMemoryInfo(ct.c_void_p(int(p._handle)),ct.byref(mem),mem.cb):
            raise ct.WinError()
        return elapsed, mem.peak


def main(old,new):
    rng=random.Random(37107)
    writer=csv.writer(sys.stdout,lineterminator='\n')
    writer.writerow(['round','backend','operation','input','ns','peak_working_set','output_bytes'])
    with tempfile.TemporaryDirectory() as directory:
        for source in ('RuneFlash','NativeArithmetic','RuneLexer'):
            path=Path(__file__).resolve().parents[1]/'examples'/(source+'.skell')
            for i in range(-1,11):
                variants=[(exe,tag,op) for exe,tag in [(old,'before'),(new,'after')] for op in ('check','compile')]
                rng.shuffle(variants)
                for exe,tag,op in variants:
                    out=Path(directory)/f'{source}{tag}{i}.ll'
                    t,peak=sample([exe,op,path]+([out] if op=='compile' else []))
                    if i>=0:
                        writer.writerow([i,tag,op,source,t,peak,out.stat().st_size if op=='compile' else 0])


if __name__=='__main__':
    main(*sys.argv[1:])
