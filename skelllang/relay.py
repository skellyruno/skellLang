"""Skell Relay 1: bounded data-only messages and experimental PSK sessions.

No transport, key exchange, agent execution, secret logging or implicit access.
Session IDs and peer identities must come from an authenticated provisioning
channel. Single-owner sessions are ephemeral; do not restore counters.
"""
from __future__ import annotations

import json
import os
import re

from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from cryptography.hazmat.primitives.kdf.hkdf import HKDF

MAGIC = b"SKELLRELAY\x01"
MAX_MESSAGE = 16384
MAX_FRAME = len(MAGIC) + 32 + 12 + 8 + MAX_MESSAGE + 16
MAX_SEQUENCE = (1 << 64) - 1
MAX_SAFE_INT = (1 << 53) - 1
IDENT = re.compile(r"[A-Za-z0-9][A-Za-z0-9._-]{0,63}\Z", re.ASCII)
KINDS = frozenset(("request", "result", "error", "event"))
FIELDS = frozenset(("v", "kind", "id", "reply_to", "operation", "payload"))
BAD_FRAME = "Invalid or unauthorized Relay frame"


class RelayError(ValueError):
    """Never includes plaintext, ciphertext or secret key material."""


def _identifier(value):
    if type(value) is not str or IDENT.fullmatch(value) is None:
        raise RelayError("Invalid Relay identifier")
    return value


def _data(value, depth=0, budget=None):
    if budget is None:
        budget = [2048, MAX_MESSAGE]
    budget[0] -= 1
    if budget[0] < 0 or budget[1] < 0:
        raise RelayError("Relay data exceeds aggregate limit")
    if depth > 8:
        raise RelayError("Relay data nesting exceeds limit")
    if value is None or type(value) is bool:
        return
    if type(value) is int and -MAX_SAFE_INT <= value <= MAX_SAFE_INT:
        return
    if type(value) is str:
        if len(value) > 8192:
            raise RelayError("Relay text exceeds limit")
        budget[1] -= len(value.encode("utf-8"))
        if budget[1] < 0:
            raise RelayError("Relay text exceeds aggregate limit")
        return
    if type(value) is list and len(value) <= 128:
        for item in value:
            _data(item, depth + 1, budget)
        return
    if type(value) is dict and len(value) <= 128:
        for k, v in value.items():
            _identifier(k)
            budget[1] -= len(k)
            _data(v, depth + 1, budget)
        return
    raise RelayError("Unsupported Relay data")


def _validate(message):
    if type(message) is not dict or frozenset(message) != FIELDS:
        raise RelayError("Invalid Relay message fields")
    if type(message["v"]) is not int or message["v"] != 1:
        raise RelayError("Unsupported Relay version")
    kind = message["kind"]
    if type(kind) is not str or kind not in KINDS:
        raise RelayError("Invalid Relay message kind")
    _identifier(message["id"])
    _identifier(message["operation"])
    reply = message["reply_to"]
    if kind in ("result", "error"):
        _identifier(reply)
    elif reply is not None:
        raise RelayError("Unexpected Relay reply reference")
    if type(message["payload"]) is not dict:
        raise RelayError("Relay payload must be an object")
    _data(message["payload"])


def encode_message(message: dict) -> bytes:
    try:
        _validate(message)
        raw = json.dumps(message, ensure_ascii=False, sort_keys=True,
                         separators=(",", ":"), allow_nan=False).encode("utf-8")
        if len(raw) > MAX_MESSAGE:
            raise RelayError("Relay message exceeds byte limit")
        return raw
    except (TypeError, ValueError, UnicodeError, RecursionError):
        raise RelayError("Invalid Relay message") from None


def _pairs(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise RelayError("Duplicate Relay field")
        result[key] = value
    return result


def _reject_constant(_):
    raise RelayError("Invalid Relay number")


def decode_message(raw: bytes) -> dict:
    if type(raw) is not bytes or len(raw) > MAX_MESSAGE:
        raise RelayError("Invalid Relay message")
    try:
        message = json.loads(raw.decode("utf-8"), object_pairs_hook=_pairs,
                             parse_constant=_reject_constant)
        _validate(message)
        return message
    except (ValueError, TypeError, UnicodeError, RecursionError):
        raise RelayError("Invalid Relay message") from None


class RelaySession:
    """Experimental pairwise, ordered, in-memory authenticated messaging.

    Each endpoint must own one instance for a fresh shared 32-byte session ID.
    The caller supplies a distinct, high-entropy pairwise key (not a password).
    Neither authentication nor encryption confers authority to execute requests.
    Do not share instances across threads; establish a new session on reconnect.
    """
    def __init__(self, key: bytes, session_id: bytes, local: str, peer: str):
        if type(key) is not bytes or len(key) != 32:
            raise RelayError("Relay requires a 256-bit pairwise key")
        if type(session_id) is not bytes or len(session_id) != 32:
            raise RelayError("Relay requires a fresh 256-bit session identifier")
        local, peer = _identifier(local), _identifier(peer)
        if local == peer:
            raise RelayError("Relay endpoints must be distinct")
        self._key = key
        self._send_context = self._context(session_id, local, peer)
        self._recv_context = self._context(session_id, peer, local)
        self._send = self._recv = 0

    @staticmethod
    def _context(session_id, sender, receiver):
        # Identifiers are ASCII and cannot contain NUL. Direction is bound.
        return (b"SkellRelay/session/v1\0" + session_id + b"\0" +
                sender.encode("ascii") + b"\0" + receiver.encode("ascii"))

    def _aead(self, salt, context):
        # Separate keys from source encryption, directions and other sessions.
        key = HKDF(algorithm=hashes.SHA256(), length=32, salt=salt,
                   info=context).derive(self._key)
        return AESGCM(key)

    def seal(self, message: dict) -> bytes:
        if self._send > MAX_SEQUENCE:
            raise RelayError("Relay session exhausted")
        raw = encode_message(message)
        salt, nonce = os.urandom(32), os.urandom(12)
        header = MAGIC + salt + nonce
        body = self._send.to_bytes(8, "big") + raw
        encrypted = self._aead(salt, self._send_context).encrypt(
            nonce, body, header + self._send_context)
        self._send += 1
        return header + encrypted

    def open(self, frame: bytes) -> dict:
        prefix = len(MAGIC)
        end = prefix + 44
        if (type(frame) is not bytes or not frame.startswith(MAGIC)
                or not end + 8 + 16 <= len(frame) <= MAX_FRAME
                or self._recv > MAX_SEQUENCE):
            raise RelayError(BAD_FRAME)
        salt, nonce = frame[prefix:prefix + 32], frame[prefix + 32:end]
        try:
            body = self._aead(salt, self._recv_context).decrypt(
                nonce, frame[end:], frame[:end] + self._recv_context)
            if len(body) < 8 or int.from_bytes(body[:8], "big") != self._recv:
                raise RelayError(BAD_FRAME)
            message = decode_message(body[8:])
        except Exception:
            raise RelayError(BAD_FRAME) from None
        self._recv += 1
        return message
