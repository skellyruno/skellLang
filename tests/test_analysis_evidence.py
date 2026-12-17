import hashlib
import json
import struct
import tempfile
import unittest
from pathlib import Path

from skelllang.analysis_evidence import inspect, reconcile_pe, archive_observation, elf_header
from skelllang.decompiler_bridge import import_inventory
from skelllang.decompiler_inventory import PE
from test_decompiler_inventory import owned_pe


def elf(bits, endian):
    width = 64 if bits == 64 else 52
    data = bytearray(width)
    data[:7] = b'\x7fELF' + bytes((2 if bits == 64 else 1, 1 if endian == '<' else 2, 1))
    fmt = endian + ('HHIQQQIHHHHHH' if bits == 64 else 'HHIIIIIHHHHHH')
    struct.pack_into(fmt, data, 16, 1, 62 if bits == 64 else 3, 1, 0, 0, 0, 0, width, 0, 0, 0, 0, 0)
    return bytes(data)


class EvidenceTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.path = self.root / 'owned.bin'
        self.path.write_bytes(owned_pe())
        self.report = self.root / 'inventory.json'

    def test_pe_snapshot_identity(self):
        raw = self.path.read_bytes()
        self.assertEqual(PE.from_snapshot(raw, self.path.name).inventory(), PE(self.path).inventory())
        result = inspect(self.path)
        self.assertEqual(result['sha256'], hashlib.sha256(raw).hexdigest())
        self.assertEqual(result['metadata']['section_count'], 1)
        self.assertEqual(self.path.read_bytes(), raw)

    def test_report_agreement_and_disagreement(self):
        raw = PE(self.path).inventory()
        self.report.write_text(json.dumps(raw))
        local = inspect(self.path)
        self.assertEqual(reconcile_pe(local, import_inventory(self.report, self.path))['status'], 'metadata-agreement-only')
        raw['sections'][0]['executable'] = True
        self.report.write_text(json.dumps(raw))
        result = reconcile_pe(local, import_inventory(self.report, self.path))
        self.assertEqual(result['status'], 'metadata-disagreement')
        self.assertEqual(result['differences'], ['executable_section_count','executable_file_bytes'])

    def test_mismatched_fingerprint(self):
        raw = PE(self.path).inventory()
        self.report.write_text(json.dumps(raw))
        imported = import_inventory(self.report, self.path)
        local = inspect(self.path)
        local['sha256'] = '0' * 64
        with self.assertRaises(ValueError):
            reconcile_pe(local, imported)

    def test_elf_endian_and_width(self):
        for bits in (32,64):
            for endian in ('<','>'):
                with self.subTest(bits=bits,endian=endian):
                    self.path.write_bytes(elf(bits,endian))
                    result = inspect(self.path)
                    self.assertEqual(result['metadata']['bits'], bits)
                    self.assertEqual(result['metadata']['byte_order'], 'little' if endian == '<' else 'big')

    def test_elf_truncation_and_table(self):
        raw = elf(64,'<')
        for size in range(len(raw)):
            with self.assertRaises(ValueError):
                elf_header(raw[:size])
        bad = bytearray(raw)
        struct.pack_into('<Q',bad,32,1000000)
        struct.pack_into('<HH',bad,54,56,1)
        with self.assertRaises(ValueError):
            elf_header(bad)

    def test_candidate_no_semantic_promotion(self):
        self.path.write_bytes(b'\0asm\x01\0\0\0')
        self.assertEqual(inspect(self.path)['status'], 'candidate-only')

    def test_archive_reuse_and_corruption(self):
        result = inspect(self.path)
        first = archive_observation(self.root/'cache', result)
        self.assertEqual(first, archive_observation(self.root/'cache', result))
        first.write_bytes(b'corruption')
        with self.assertRaises(ValueError):
            archive_observation(self.root/'cache', result)

if __name__ == '__main__': unittest.main()
