import ctypes
import platform
import random
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path
from skelllang.analysis_f64_lift import lift


class LiftTests(unittest.TestCase):
    def test_mix(self):
        m=lift(bytes.fromhex('f20f5cc8 f20f59ca f20f58c1 c3'),3)
        self.assertEqual(m.evaluate(1.,3.,.25),1.5)
        self.assertIn('skell let v0 = a1 - a0',m.rune_source())
        self.assertEqual([s.kind for s in m.steps],['number']*3)

    def test_reject(self):
        for data in ('','90c3','eb00c3','f20f5800c3','f20f58c7c3','c390','f20f58c1','f20f5ec1c3','0f28c7c3'):
            with self.subTest(data=data),self.assertRaises(ValueError): lift(bytes.fromhex(data),2)

    def test_moves(self):
        for data in ('660f28c1c3','0f28c1c3','f20f10c1c3','f20f11c8c3','660f29c8c3'):
            self.assertEqual(lift(bytes.fromhex(data),2).evaluate(1.,2.),2.)

    @unittest.skipUnless(platform.system()=='Linux' and platform.machine()=='x86_64' and shutil.which('clang') and shutil.which('objcopy'),'owned native fixture needs Linux x86-64 Clang/binutils')
    def test_native(self):
        expressions=['a+(b-a)*c','(a+b)*(c-d)','(a*b)+(c*d)','(a-b)*(a+b)','d-c*b+a','(d+a)*(b-c)','a*b*c*d','(a+b)-(c+d)']
        rng=random.Random(1216)
        with tempfile.TemporaryDirectory() as folder:
            p=Path(folder)
            for i,expr in enumerate(expressions):
                with self.subTest(expr=expr):
                    src,obj,raw,lib=(p/f'f{i}.{ext}' for ext in ('c','o','bin','so'))
                    src.write_text(f'double owned(double a,double b,double c,double d){{return {expr};}}\n')
                    for args in (['clang','-O2','-ffp-contract=off','-c',str(src),'-o',str(obj)],['objcopy','-O','binary','--only-section=.text',str(obj),str(raw)],['clang','-O2','-ffp-contract=off','-shared','-fPIC',str(src),'-o',str(lib)]):
                        subprocess.run(args,check=True,capture_output=True,timeout=20)
                    recovered=lift(raw.read_bytes(),4)
                    fn=ctypes.CDLL(str(lib)).owned
                    fn.argtypes=[ctypes.c_double]*4;fn.restype=ctypes.c_double
                    for _ in range(512):
                        x=[rng.uniform(-2.,2.) for _ in range(4)]
                        self.assertEqual(struct.pack('d',recovered.evaluate(*x)),struct.pack('d',fn(*x)))
                    for x in ((-0.,0.,-0.,1.),(0.,-0.,1.,-0.)):
                        self.assertEqual(struct.pack('d',recovered.evaluate(*x)),struct.pack('d',fn(*x)))

if __name__=='__main__': unittest.main()
