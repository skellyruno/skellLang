import struct
import unittest
from skelllang.analysis_segments import segment_inventory


def fixture(wide=True, little=True):
    e = '<' if little else '>'
    h, p = (64,56) if wide else (52,32)
    b = bytearray(512)
    b[:7] = b'\x7fELF' + bytes([2 if wide else 1,1 if little else 2,1])
    struct.pack_into(e+('HHIQQQIHHHHHH' if wide else 'HHIIIIIHHHHHH'),b,16,3,62 if wide else 3,1,0x1000,h,0,0,h,p,1,0,0,0)
    if wide:
        struct.pack_into(e+'IIQQQQQQ',b,h,1,5,256,0x1000,0,128,128,1)
    else:
        struct.pack_into(e+'IIIIIIII',b,h,1,256,0x1000,0,128,128,5,1)
    return b

class SegmentsTests(unittest.TestCase):
    def test_all_endian_widths(self):
        for wide in (False,True):
            for little in (False,True):
                result=segment_inventory(bytes(fixture(wide,little)))
                self.assertEqual(result['header']['section_header_count'],0)
                self.assertEqual(len(result['load_segments']),1)
                self.assertTrue(result['entry_in_executable_file_range'])
                self.assertEqual(result['load_segments'][0]['file_bytes'],128)
    def test_truncation(self):
        b=fixture()
        for n in range(384):
            with self.subTest(n=n), self.assertRaises(ValueError): segment_inventory(bytes(b[:n]))
    def test_invalid_mem_extent(self):
        b=fixture();struct.pack_into('<Q',b,64+40,127)
        with self.assertRaises(ValueError):segment_inventory(bytes(b))
    def test_invalid_alignment(self):
        b=fixture();struct.pack_into('<Q',b,64+48,3)
        with self.assertRaises(ValueError):segment_inventory(bytes(b))
    def test_virtual_overflow(self):
        b=fixture();struct.pack_into('<Q',b,64+16,(1<<64)-64)
        with self.assertRaises(ValueError):segment_inventory(bytes(b))
    def test_entry_not_file_backed(self):
        b=fixture();struct.pack_into('<Q',b,24,0x1090);struct.pack_into('<Q',b,64+40,256)
        self.assertFalse(segment_inventory(bytes(b))['entry_in_executable_file_range'])
    def test_identity(self):
        import hashlib
        b=bytes(fixture());self.assertEqual(segment_inventory(b)['sha256'],hashlib.sha256(b).hexdigest())

if __name__=='__main__':unittest.main()
