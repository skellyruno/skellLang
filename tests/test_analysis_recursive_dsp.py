import unittest
try:
    import numpy as np
except ImportError:
    np=None

@unittest.skipIf(np is None,'optional NumPy research dependency unavailable')
class RecursiveTests(unittest.TestCase):
    def setUp(self):
        from skelllang.analysis_recursive_dsp import discover_recursive
        from skelllang.analysis_discovery import simulate
        self.discover=discover_recursive
        self.simulate=simulate
        self.x=np.random.default_rng(501).uniform(-.8,.8,512)

    def test_recursive_cubic(self):
        for b,a,k in (([.2],[.3],.4),([.2,-.1],[.3,-.15],-.2)):
            y=self.simulate(self.x,b,a,k)
            r=self.discover(self.x.tolist(),y.tolist())
            self.assertEqual(r['family'],'recursive-cubic')
            z=np.random.default_rng(502).uniform(-.9,.9,1024)
            np.testing.assert_allclose(self.simulate(z,r['b'],r['feedback'],r['cubic']),self.simulate(z,b,a,k),atol=1e-8,rtol=0)

    def test_linear_abstention(self):
        y=self.simulate(self.x,[.25],[.2])
        self.assertEqual(self.discover(self.x.tolist(),y.tolist())['status'],'abstain')

    def test_nonlinear_without_feedback(self):
        y=self.simulate(self.x,[.25],[],.4)
        self.assertEqual(self.discover(self.x.tolist(),y.tolist())['status'],'abstain')

    def test_tanh_abstention(self):
        self.assertEqual(self.discover(self.x.tolist(),np.tanh(self.x).tolist())['status'],'abstain')

    def test_invalid(self):
        with self.assertRaises(ValueError):self.discover([0.]*128,[0.]*129)
        self.assertEqual(self.discover([0.]*128,[0.]*128)['status'],'abstain')
