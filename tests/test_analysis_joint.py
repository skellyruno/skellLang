import unittest
from skelllang.analysis_joint import make_reference, validate_reference, verify_artifact, reference_id


class JointTests(unittest.TestCase):
    def setUp(self):
        self.raw = b'{"family":"fir"}'
        self.ref = make_reference('skelllang', 'dsp-model-proposal', self.raw, 'a'*64, 'b'*64)

    def test_integrity(self):
        self.assertTrue(verify_artifact(self.ref, self.raw))
        self.assertFalse(verify_artifact(self.ref, self.raw+b' '))

    def test_stable_id(self):
        self.assertEqual(reference_id(self.ref), reference_id(dict(reversed(list(self.ref.items())))))

    def test_distinct_producers(self):
        other = make_reference('skellforge', 'dsp-model-proposal', self.raw, 'a'*64, 'c'*64)
        self.assertNotEqual(reference_id(self.ref), reference_id(other))

    def test_reject_extra_claims(self):
        for key in ('verified', 'ground_truth', 'weights', 'secret'):
            with self.subTest(key=key), self.assertRaises(ValueError):
                validate_reference(dict(self.ref, **{key: True}))

    def test_reject_malformed(self):
        for key,value in [('engine', []), ('engine', 'unknown'), ('kind', 'binary-code'), ('schema', 'v2'), ('input_sha256', 'ABC')]:
            with self.subTest(key=key), self.assertRaises(ValueError):
                validate_reference(dict(self.ref, **{key: value}))
        with self.assertRaises(ValueError):
            verify_artifact(self.ref, b'')

if __name__ == '__main__': unittest.main()
