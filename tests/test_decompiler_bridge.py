import hashlib
import json
import tempfile
import unittest
from pathlib import Path
from skelllang.decompiler_bridge import import_inventory, MAX_REPORT

class BridgeTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.binary = Path(self.tmp.name) / 'owned-fixture.bin'
        self.report = Path(self.tmp.name) / 'inventory.json'
        self.binary.write_bytes(b'owned synthetic fixture' * 50)
        self.data = {'name': 'private-name.bin', 'bytes': self.binary.stat().st_size,
                     'sha256': hashlib.sha256(self.binary.read_bytes()).hexdigest(),
                     'image_base': '0x140000000', 'sections': [{'name': '.text', 'rva': '0x1000', 'file_size': 64, 'virtual_size': 50, 'executable': True}]}
    def run_import(self):
        self.report.write_text(json.dumps(self.data))
        return import_inventory(self.report, self.binary)
    def test_valid_and_deterministic(self):
        a = self.run_import()
        self.assertEqual(a, self.run_import())
        self.assertEqual(a['reported_executable_file_bytes'],64)
        self.assertNotIn('private-name',json.dumps(a))
        self.assertEqual(a['semantic_status'],'unverified-producer-metadata')
    def test_wrong_hash(self):
        self.data['sha256'] = '0'*64
        with self.assertRaises(ValueError): self.run_import()
    def test_wrong_size(self):
        self.data['bytes'] += 1
        with self.assertRaises(ValueError): self.run_import()
    def test_changed_binary_same_size(self):
        self.binary.write_bytes(b'x'*self.data['bytes'])
        with self.assertRaises(ValueError): self.run_import()
    def test_duplicate_fields(self):
        self.report.write_text('{"name":"a","name":"b"}')
        with self.assertRaises(ValueError): import_inventory(self.report,self.binary)
    def test_unknown_field(self):
        self.data['pseudocode'] = 'not accepted'
        with self.assertRaises(ValueError): self.run_import()
    def test_integer_bool(self):
        self.data['sections'][0]['file_size'] = True
        with self.assertRaises(ValueError): self.run_import()
    def test_rva_overflow(self):
        self.data['sections'][0]['rva'] = '0xffffffff'
        with self.assertRaises(ValueError): self.run_import()
    def test_section_count(self):
        self.data['sections'] *= 97
        with self.assertRaises(ValueError): self.run_import()
    def test_section_type(self):
        self.data['sections'][0]['executable'] = 1
        with self.assertRaises(ValueError): self.run_import()
    def test_oversized_report(self):
        self.report.write_bytes(b'x'*(MAX_REPORT+1))
        with self.assertRaises(ValueError): import_inventory(self.report,self.binary)
    def test_input_preservation(self):
        before = self.binary.read_bytes()
        self.run_import()
        self.assertEqual(before,self.binary.read_bytes())
    def test_missing_file(self):
        with self.assertRaises(OSError): import_inventory(self.report,self.binary)

if __name__ == '__main__': unittest.main()
