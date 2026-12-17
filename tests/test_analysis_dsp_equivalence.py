import math
import random
import unittest
from fractions import Fraction
from skelllang.analysis_dsp_equivalence import compare_transfer


class TransferProofTests(unittest.TestCase):
    def test_identity(self):
        self.assertTrue(compare_transfer([1, .25], [1, -.5], [1, .25], [1, -.5])['equal'])

    def test_scaled(self):
        self.assertTrue(compare_transfer([1, .25], [1, -.5], [4, 1], [4, -2])['equal'])

    def test_cancelled_factor(self):
        self.assertTrue(compare_transfer([1, 1], [1, -.5], [1, .75, -.25], [1, -.75, .125])['equal'])

    def test_trailing_zeros(self):
        self.assertTrue(compare_transfer([0, 1, 0], [1, 0], [0, 1], [1])['equal'])

    def test_delay_difference(self):
        result = compare_transfer([0, 1], [1], [0, 0, 1], [1])
        self.assertFalse(result['equal'])
        self.assertEqual(result['first_differing_power'], 1)

    def test_one_ulp_difference(self):
        self.assertFalse(compare_transfer([1.0], [1], [math.nextafter(1., 2.)], [1])['equal'])

    def test_zero_response(self):
        self.assertTrue(compare_transfer([0], [1, -.5], [0, 0], [1, .25])['equal'])

    def test_reject_invalid(self):
        for a in ([], [0], [float('nan')], [float('inf')], [True], ['1'], [2**54], [1]*65):
            with self.subTest(a=a), self.assertRaises(ValueError):
                compare_transfer([1], a, [1], [1])

    def test_independent_rational_frequency_points(self):
        rng = random.Random(87291)
        def evaluate(c, x):
            return sum((Fraction(v)*x**i for i,v in enumerate(c)), Fraction(0))
        for _ in range(100):
            b = [rng.randint(-8,8) for _ in range(4)]
            a = [1]+[rng.randint(-8,8) for _ in range(3)]
            factor = rng.choice([2,4,-2,-4])
            c, d = [v*factor for v in b], [v*factor for v in a]
            self.assertTrue(compare_transfer(b,a,c,d)['equal'])
            for x in (Fraction(1,7), Fraction(-1,11), Fraction(2,3)):
                self.assertEqual(evaluate(b,x)*evaluate(d,x), evaluate(c,x)*evaluate(a,x))
            c[-1] += 1
            self.assertFalse(compare_transfer(b,a,c,d)['equal'])

if __name__ == '__main__': unittest.main()
