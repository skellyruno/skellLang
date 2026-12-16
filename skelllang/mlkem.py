"""Optional ML-KEM-768 provider adapter. Independent of the vault file format.

This primitive does not authenticate peers. Use an authenticated protocol.
A modified ciphertext of valid size may yield a different shared secret.
"""
from __future__ import annotations


def _provider():
    try:
        from pqcrypto.kem import ml_kem_768
    except ImportError as exc:
        raise RuntimeError("ML-KEM-768 requires the optional pqcrypto==1.0.0 provider") from exc
    return ml_kem_768


def _check(value: bytes, length: int) -> None:
    if not isinstance(value, bytes) or len(value) != length:
        raise ValueError("incorrect ML-KEM-768 input type or length")


def generate_keypair() -> tuple[bytes, bytes]:
    """Return public and private key bytes, in that order."""
    return _provider().keygen()


def encapsulate(public_key: bytes) -> tuple[bytes, bytes]:
    """Return the ciphertext followed by the shared secret."""
    kem = _provider()
    _check(public_key, kem.PUBLIC_KEY_SIZE)
    return kem.encaps(public_key)


def decapsulate(private_key: bytes, ciphertext: bytes) -> bytes:
    kem = _provider()
    _check(private_key, kem.SECRET_KEY_SIZE)
    _check(ciphertext, kem.CIPHERTEXT_SIZE)
    return kem.decaps(private_key, ciphertext)
