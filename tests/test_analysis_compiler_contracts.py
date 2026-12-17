"""Owned manifests and defensive cryptographic correctness gates."""
import copy
import hashlib
import hmac
import unittest
from unittest.mock import patch

from skelllang.analysis_contracts import controls_from_manifest
from skelllang.native_controls import compile_controls, manifest


class ContractTests(unittest.TestCase):
    def test_roundtrip(self):
        for source in ('skell-native 1\nparameter gain 1 "Gain" -12 12 0 1\n',
                       'skell-native 2\nparameter wet 10 "Wet" 0 100 100 1 0 "%" automate\nparameter bypass 11 "Bypass" 0 1 0 1 1 "" bypass\n'):
            with self.subTest(source=source):
                recovered = controls_from_manifest(manifest(source))
                self.assertEqual(compile_controls(recovered), compile_controls(source))
                self.assertEqual(manifest(recovered), manifest(source))

    def test_reject_noncanonical_and_extra_fields(self):
        valid = manifest('skell-native 1\nparameter gain 1 "Gain" -12 12 0 1\n')
        for field, value in [('steps',1), ('title','Gain\nparameter rogue'), ('id',True), ('extra','bad')]:
            changed = copy.deepcopy(valid)
            changed['controls'][0][field] = value
            with self.subTest(field=field), self.assertRaises(ValueError):
                controls_from_manifest(changed)


class CipherQualification(unittest.TestCase):
    def setUp(self):
        try:
            from skelllang import cipher
        except ModuleNotFoundError as exc:
            if exc.name and exc.name.startswith('cryptography'):
                self.skipTest('optional cipher dependency unavailable')
            raise
        self.cipher = cipher

    def test_rfc5869_primitive_and_domain_separation(self):
        from cryptography.hazmat.primitives import hashes
        from cryptography.hazmat.primitives.kdf.hkdf import HKDF
        result = HKDF(algorithm=hashes.SHA256(), length=42,
                      salt=bytes(range(13)), info=bytes(range(240,250))).derive(bytes([11])*22)
        self.assertEqual(result.hex(), '3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865')
        # Public synthetic test values only. Independent RFC 5869 extract/expand.
        master, salt = bytes(range(32)), bytes(range(32,64))
        prk = hmac.new(salt, master, hashlib.sha256).digest()
        expected = hmac.new(prk, b'SkellCipher/source/v1/aes-256-gcm\x01', hashlib.sha256).digest()
        self.assertEqual(self.cipher._derive(master,salt), expected)
        self.assertNotEqual(self.cipher._derive(master,bytes(32)), expected)

    def test_authenticated_envelope_rejects_corruption(self):
        # All values are generated synthetic test data, not real credentials.
        cipher = self.cipher
        master = bytes(range(32))
        source = b'skell-native 1\nparameter gain 1 "Gain" -12 12 0 1\n'
        with patch.object(cipher.os, 'urandom', side_effect=[bytes(range(32)), bytes(range(12))]):
            blob = cipher.encrypt_source(source, 'fixture', master)
        self.assertEqual(cipher.decrypt_source(blob, lambda _: master), source)
        for i in range(len(blob)):
            mutated = bytearray(blob)
            mutated[i] ^= 1
            with self.subTest(offset=i), self.assertRaises(cipher.CipherError):
                cipher.decrypt_source(bytes(mutated), lambda _: master)
        with self.assertRaises(cipher.CipherError):
            cipher.decrypt_source(blob, lambda _: bytes(32))

if __name__ == '__main__': unittest.main()
