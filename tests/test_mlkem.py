import hmac
import unittest
from skelllang import mlkem

try:
    from pqcrypto.kem import ml_kem_768
except ImportError:
    ml_kem_768 = None


@unittest.skipUnless(ml_kem_768, "optional ML-KEM provider absent")
class ProviderTest(unittest.TestCase):
    def test_round_trip_and_rejection(self):
        public, private = mlkem.generate_keypair()
        ciphertext, secret = mlkem.encapsulate(public)
        self.assertEqual((len(public), len(private), len(ciphertext), len(secret)), (1184, 2400, 1088, 32))
        self.assertTrue(hmac.compare_digest(mlkem.decapsulate(private, ciphertext), secret))
        altered = bytes([ciphertext[0] ^ 1]) + ciphertext[1:]
        self.assertFalse(hmac.compare_digest(mlkem.decapsulate(private, altered), secret))
        with self.assertRaises(ValueError):
            mlkem.decapsulate(private, ciphertext[:-1])
        with self.assertRaises(ValueError):
            mlkem.encapsulate(public[:-1])

    def test_independent_keys_and_implicit_rejection(self):
        a, private_a = mlkem.generate_keypair()
        b, private_b = mlkem.generate_keypair()
        self.assertNotEqual(a, b)
        for _ in range(32):
            ciphertext, secret = mlkem.encapsulate(a)
            self.assertTrue(hmac.compare_digest(mlkem.decapsulate(private_a, ciphertext), secret))
            self.assertFalse(hmac.compare_digest(mlkem.decapsulate(private_b, ciphertext), secret))
            # FIPS 203 implicit rejection: same invalid ciphertext and key
            # produce the same rejection secret, not a validity oracle.
            altered = ciphertext[:-1] + bytes([ciphertext[-1] ^ 1])
            reject = mlkem.decapsulate(private_a, altered)
            self.assertEqual(len(reject), 32)
            self.assertFalse(hmac.compare_digest(reject, secret))
            self.assertTrue(hmac.compare_digest(reject, mlkem.decapsulate(private_a, altered)))
        with self.assertRaises(ValueError):
            mlkem.decapsulate(private_a[:-1], ciphertext)
        with self.assertRaises(ValueError):
            mlkem.encapsulate(bytearray(a))
