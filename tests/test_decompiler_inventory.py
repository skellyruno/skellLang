import hashlib
import struct
import tempfile
import unittest
from pathlib import Path
from skelllang.decompiler_inventory import PE, PEFormatError, classify, identify

def owned_pe():
    # Synthetic, non-executable fixture: metadata only.
    data = bytearray(1024)
    data[:2] = b"MZ"
    struct.pack_into("<I", data, 60, 64)
    data[64:68] = b"PE\0\0"
    struct.pack_into("<HH", data, 68, 0x8664, 1)
    struct.pack_into("<H", data, 84, 240)
    struct.pack_into("<H", data, 88, 0x20b)
    struct.pack_into("<Q", data, 112, 0x140000000)
    struct.pack_into("<8sIIIIIIHHI", data, 328, b".data", 32, 4096, 32, 512, 0, 0, 0, 0, 0x40000040)
    return bytes(data)

class TestDecompilerInventory(unittest.TestCase):
    def test_candidates(self):
        for raw, expected in [
            (owned_pe(), "PE32+-x64"),
            (b"\x7fELF\x02\x01\x01"+bytes(9), "ELF"),
            (b"\xfe\xed\xfa\xcf", "Mach-O-thin-candidate"),
            (b"\xca\xfe\xba\xbe", "Java-class-or-Mach-O-fat-candidate"),
            (b"\0asm\x01\0\0\0", "Wasm-v1-candidate"),
            (b"dex\n035\0", "DEX-candidate"),
            (b"PK\x03\x04", "ZIP-container-candidate"),
            (b"plain text", "unknown")]:
            with self.subTest(expected=expected):
                self.assertEqual(classify(raw), expected)

    def test_bad_headers(self):
        for raw, expected in [(b"MZ","invalid-PE-header"),(b"\x7fELF","invalid-ELF-header"),(b"\0asm\x02\0\0\0","Wasm-unsupported-version")]:
            self.assertEqual(classify(raw),expected)

    def test_inventory_and_identity(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d)/"owned.bin"
            raw = owned_pe()
            path.write_bytes(raw)
            identity = identify(path)
            inv = PE(path).inventory()
            self.assertEqual(identity["sha256"], hashlib.sha256(raw).hexdigest())
            self.assertEqual(identity["sha256"], inv["sha256"])
            self.assertEqual(inv["sections"], [{"name":".data","rva":"0x1000","file_size":32,"virtual_size":32,"executable":False}])
            self.assertEqual(path.read_bytes(),raw)

    def test_bad_section(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d)/"owned.bin"
            raw = bytearray(owned_pe())
            struct.pack_into("<I",raw,328+20,1020)
            path.write_bytes(raw)
            with self.assertRaises(PEFormatError):
                PE(path)

    def test_empty(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d)/"empty"
            path.touch()
            with self.assertRaises(ValueError):
                identify(path)

if __name__ == "__main__":
    unittest.main()
