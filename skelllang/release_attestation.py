"""Offline release artifact verification; no private signing keys in this module.
Trust the public key and expected release policy from an independent channel.
This authenticates bytes, not execution or secrecy; never run in an audio callback.
"""
import hashlib
import hmac
import json
import re
from cryptography.exceptions import InvalidSignature
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey

DOMAIN = b'SkellCrypt/release-attestation/v1\x00'
MAX_MANIFEST = 1024
MAX_ARTIFACT = 64 * 1024 * 1024
FIELDS = {'schema', 'product', 'sequence', 'sha256', 'bytes'}
PRODUCT = re.compile(r'[a-z][a-z0-9-]{0,63}\Z', re.ASCII)
HEX = re.compile(r'[0-9a-f]{64}\Z', re.ASCII)


def manifest_bytes(product, sequence, artifact):
    if type(product) is not str or not PRODUCT.fullmatch(product):
        raise ValueError('invalid product')
    if type(sequence) is not int or not 1 <= sequence <= 2**53-1:
        raise ValueError('invalid sequence')
    if type(artifact) is not bytes or not 1 <= len(artifact) <= MAX_ARTIFACT:
        raise ValueError('invalid artifact')
    record = {'schema':'skell.release.v1','product':product,'sequence':sequence,
              'sha256':hashlib.sha256(artifact).hexdigest(),'bytes':len(artifact)}
    return json.dumps(record,sort_keys=True,separators=(',',':')).encode('ascii')


def verify_release(public_key, manifest, signature, artifact, *, product, minimum_sequence):
    """Fail closed; caller owns the trusted key and durable anti-rollback policy."""
    if (type(public_key) is not bytes or len(public_key)!=32 or
        type(signature) is not bytes or len(signature)!=64 or
        type(manifest) is not bytes or not 1<=len(manifest)<=MAX_MANIFEST or
        type(artifact) is not bytes or not 1<=len(artifact)<=MAX_ARTIFACT or
        type(product) is not str or not PRODUCT.fullmatch(product) or
        type(minimum_sequence) is not int or not 1<=minimum_sequence<=2**53-1):
        return False
    try:
        Ed25519PublicKey.from_public_bytes(public_key).verify(signature, DOMAIN+manifest)
        r=json.loads(manifest)
        if type(r) is not dict or set(r)!=FIELDS or r['schema']!='skell.release.v1':
            return False
        if (type(r['sequence']) is not int or not minimum_sequence<=r['sequence']<=2**53-1 or
            type(r['bytes']) is not int or r['bytes']!=len(artifact) or r['product']!=product or
            type(r['sha256']) is not str or not HEX.fullmatch(r['sha256'])):
            return False
        expected=manifest_bytes(product,r['sequence'],artifact)
        return hmac.compare_digest(manifest,expected)
    except (InvalidSignature,ValueError,TypeError,UnicodeError,RecursionError,OverflowError):
        return False
