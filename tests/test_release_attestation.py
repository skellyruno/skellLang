import hashlib
import json
import unittest
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from skelllang.release_attestation import DOMAIN, manifest_bytes, verify_release


class ReleaseTests(unittest.TestCase):
    def setUp(self):
        self.key=Ed25519PrivateKey.generate()
        self.pub=self.key.public_key().public_bytes_raw()
        self.data=b'owned synthetic release fixture'
        self.manifest=manifest_bytes('skell-fixture',7,self.data)
        self.sig=self.key.sign(DOMAIN+self.manifest)

    def check(self, **kw):
        args=dict(public_key=self.pub,manifest=self.manifest,signature=self.sig,artifact=self.data,product='skell-fixture',minimum_sequence=7)
        args.update(kw)
        return verify_release(**args)

    def test_valid(self): self.assertTrue(self.check())
    def test_wrong_key(self): self.assertFalse(self.check(public_key=Ed25519PrivateKey.generate().public_key().public_bytes_raw()))
    def test_wrong_product(self): self.assertFalse(self.check(product='other'))
    def test_rollback(self): self.assertFalse(self.check(minimum_sequence=8))
    def test_artifact_mutation(self):
        for i in range(len(self.data)):
            b=bytearray(self.data); b[i]^=1
            self.assertFalse(self.check(artifact=bytes(b)))
    def test_manifest_mutation(self):
        for i in range(len(self.manifest)):
            b=bytearray(self.manifest);b[i]^=1
            self.assertFalse(self.check(manifest=bytes(b)))
    def test_signature_mutation(self):
        for i in range(len(self.sig)):
            b=bytearray(self.sig);b[i]^=1
            self.assertFalse(self.check(signature=bytes(b)))
    def test_self_issued_digest_not_authority(self):
        changed=b'another synthetic artifact'
        unsigned=manifest_bytes('skell-fixture',7,changed)
        self.assertIn(hashlib.sha256(changed).hexdigest().encode(),unsigned)
        self.assertFalse(self.check(manifest=unsigned,artifact=changed))
        outsider=Ed25519PrivateKey.generate()
        self.assertFalse(self.check(manifest=unsigned,artifact=changed,signature=outsider.sign(DOMAIN+unsigned)))
    def test_signed_noncanonical(self):
        for manifest in (self.manifest+b' ',b'{}',b'{"sequence":true}',b'['*500+b']'*500):
            self.assertFalse(self.check(manifest=manifest,signature=self.key.sign(DOMAIN+manifest)))
    def test_bounds(self):
        for kw in (dict(signature=b''),dict(manifest=b'x'*1025),dict(artifact=b''),dict(minimum_sequence=True),dict(public_key=b'x'*31)):
            self.assertFalse(self.check(**kw))
    def test_domain_separation(self): self.assertFalse(self.check(signature=self.key.sign(self.manifest)))
    def test_fresh_fixtures(self):
        for n in range(1,33):
            data=hashlib.sha256(str(n).encode()).digest()*n
            m=manifest_bytes('skell-fixture',n,data);sig=self.key.sign(DOMAIN+m)
            self.assertTrue(self.check(manifest=m,signature=sig,artifact=data,minimum_sequence=n))
            self.assertFalse(self.check(manifest=m,signature=sig,artifact=data,minimum_sequence=n+1))

if __name__=='__main__': unittest.main()
