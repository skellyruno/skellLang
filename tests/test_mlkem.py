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
        self.assertEqual((len(public), len(ciphertext), len(secret)), (1184, 1088, 32))
        self.assertTrue(hmac.compare_digest(mlkem.decapsulate(private, ciphertext), secret))
        altered = bytes([ciphertext[0] ^ 1]) + ciphertext[1:]
        self.assertFalse(hmac.compare_digest(mlkem.decapsulate(private, altered), secret))
        with self.assertRaises(ValueError):
            mlkem.decapsulate(private, ciphertext[:-1])
        with self.assertRaises(ValueError):
            mlkem.encapsulate(public[:-1])
