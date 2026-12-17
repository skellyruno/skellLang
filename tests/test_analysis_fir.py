import random
import unittest
from skelllang.analysis_fir import FIRModel, discover, qualify, qualify_batch
from skelllang.analysis_dsp_equivalence import compare_transfer


def independent(taps, signal):
    out = [0.] * len(signal)
    for i, value in enumerate(signal):
        for j, tap in enumerate(taps):
            if i+j < len(out):
                out[i+j] += value*tap
    return out


class FIRTests(unittest.TestCase):
    def test_seeded_discovery(self):
        rng = random.Random(261216)
        for _ in range(64):
            taps = [rng.randint(-4,4)/64 for _ in range(rng.randint(1,32))]
            model = discover(independent(taps,[1]+[0]*127))
            self.assertTrue(compare_transfer(taps,[1],model.taps,[1])['equal'])
            signal = [rng.randint(-16,16)/32 for _ in range(257)]
            observed = independent(taps,signal)
            self.assertTrue(qualify(model,signal,observed)['passed'])
            observed[-1] += .01
            self.assertFalse(qualify(model,signal,observed)['passed'])

    def test_reject_unobserved_tail(self):
        for y in ([1], [1]+[0]*63+[.1], [float('nan')]+[0]*64):
            with self.assertRaises(ValueError): discover(y)

    def test_nonlinear_holdout(self):
        model = discover([1]+[0]*64)
        self.assertFalse(qualify(model,[.5,-.5],[.25,.25])['passed'])

    def test_batch_order(self):
        model = FIRModel((.5,.25))
        cases = [([.25]*n,independent(model.taps,[.25]*n)) for n in range(1,17)]
        self.assertEqual(qualify_batch(model,cases),qualify_batch(model,cases,workers=4))

    def test_bounds(self):
        for taps in ((),(True,),(float('inf'),),(1,)*65):
            with self.assertRaises(ValueError): FIRModel(taps)
        model=FIRModel((1.,))
        with self.assertRaises(ValueError): qualify(model,[1],[1,2])
        with self.assertRaises(ValueError): qualify_batch(model,[],workers=4)
        with self.assertRaises(ValueError): qualify_batch(model,[([1],[1])],workers=9)

if __name__ == '__main__': unittest.main()
