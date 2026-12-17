import unittest
try:
    import numpy as np
except ImportError:
    np = None

@unittest.skipIf(np is None, 'optional NumPy research dependency unavailable')
class DiscoveryTests(unittest.TestCase):
    def setUp(self):
        from skelllang.analysis_discovery import discover, simulate
        self.discover, self.simulate = discover, simulate
        self.x = np.random.default_rng(83).uniform(-.7,.7,512)

    def check(self,b,a,cubic,family):
        y=self.simulate(self.x,b,a,cubic)
        r=self.discover(self.x.tolist(),y.tolist())
        self.assertEqual(r['family'],family)
        z=np.random.default_rng(207).uniform(-.9,.9,1024)
        np.testing.assert_allclose(self.simulate(z,r['b'],r['feedback'],r['cubic']),self.simulate(z,b,a,cubic),rtol=0,atol=1e-8)

    def test_fir(self): self.check([.25,-.1,.03],[],0.,'fir')
    def test_iir(self): self.check([.25,.04],[.2,-.15],0.,'iir')
    def test_cubic(self): self.check([.25],[],.4,'cubic')
    def test_unsupported(self):
        self.assertEqual(self.discover(self.x.tolist(),np.tanh(1.4*self.x).tolist())['status'],'abstain')
    def test_invalid(self):
        for x in ([0.]*127,[float('nan')]*128,[True]*128,[17]*128):
            with self.assertRaises(ValueError): self.discover(x,[0.]*128)
    def test_rank_deficient(self):
        self.assertEqual(self.discover([0.]*128,[0.]*128)['status'],'abstain')

if __name__=='__main__':unittest.main()
