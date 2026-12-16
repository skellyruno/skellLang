import json
import os
import unittest
from skelllang.relay import (RelaySession, RelayError, encode_message,
                            decode_message, MAX_MESSAGE)


def message(kind="request", reply=None):
    return {"v": 1, "kind": kind, "id": "m1", "reply_to": reply,
            "operation": "audio.analyze", "payload": {"frames": 512, "text": "骨"}}


class RelayTests(unittest.TestCase):
    def setUp(self):
        self.key, self.sid = os.urandom(32), os.urandom(32)
        self.a = RelaySession(self.key, self.sid, "agent.a", "agent.b")
        self.b = RelaySession(self.key, self.sid, "agent.b", "agent.a")

    def test_structured_round_trip(self):
        m = message()
        self.assertEqual(decode_message(encode_message(m)), m)
        f = self.a.seal(m)
        self.assertNotIn(b"audio.analyze", f)
        self.assertEqual(self.b.open(f), m)
        answer = message("result", "m1")
        self.assertEqual(self.a.open(self.b.seal(answer)), answer)

    def test_tamper_and_replay_do_not_advance(self):
        f = self.a.seal(message())
        for index in (0, 12, 42, len(f)-1):
            bad = bytearray(f)
            bad[index] ^= 1
            with self.assertRaises(RelayError):
                self.b.open(bytes(bad))
        self.assertEqual(self.b.open(f), message())
        with self.assertRaises(RelayError):
            self.b.open(f)
        self.assertEqual(self.b.open(self.a.seal(message())), message())

    def test_wrong_key_session_direction_and_identity(self):
        frame = self.a.seal(message())
        for other in (RelaySession(os.urandom(32), self.sid, "agent.b", "agent.a"),
                      RelaySession(self.key, os.urandom(32), "agent.b", "agent.a"),
                      RelaySession(self.key, self.sid, "agent.b", "agent.c"), self.a):
            with self.assertRaises(RelayError):
                other.open(frame)
        self.assertEqual(self.b.open(frame), message())

    def test_out_of_order(self):
        first, second = self.a.seal(message()), self.a.seal(message())
        with self.assertRaises(RelayError):
            self.b.open(second)
        self.b.open(first)
        self.b.open(second)

    def test_invalid_message(self):
        for change in ({"v": True}, {"kind": []}, {"kind": "execute"},
                       {"reply_to": "bad"}, {"payload": {"value": float("nan")}},
                       {"payload": {"value": 1 << 53}}, {"payload": {"value": "\ud800"}},
                       {"payload": {"value": "x" * 8193}}, {"payload": {"x": 1.5}},
                       {"extra": "bad"}):
            with self.assertRaises(RelayError):
                self.a.seal(dict(message(), **change))
        self.assertEqual(self.b.open(self.a.seal(message())), message())

    def test_parse_limits(self):
        for raw in (b'{"v":1,"v":1}', b"x" * (MAX_MESSAGE + 1), b"\xff",
                    b"[" * 2000 + b"]" * 2000, b'{"x":NaN}'):
            with self.assertRaises(RelayError):
                decode_message(raw)
        deep = []
        for _ in range(10):
            deep = [deep]
        with self.assertRaises(RelayError):
            encode_message(dict(message(), payload={"nested": deep}))

    def test_reject_invalid_provisioning(self):
        for key, sid, local, peer in ((b"short", self.sid, "a", "b"),
                                      (self.key, b"short", "a", "b"),
                                      (self.key, self.sid, "a", "a"),
                                      (self.key, self.sid, "a\0", "b")):
            with self.assertRaises(RelayError):
                RelaySession(key, sid, local, peer)

    def test_aggregate_limits(self):
        shared = ["x"] * 128
        with self.assertRaises(RelayError):
            encode_message(dict(message(), payload={"many": [shared] * 128}))
        with self.assertRaises(RelayError):
            encode_message(dict(message(), payload={"many": ["x" * 8192] * 4}))
        self.assertEqual(self.b.open(self.a.seal(message())), message())
