import unittest
from skelllang.relay import RelayError
from skelllang.relay_policy import Admission, Rule, Field


def request(mid="m1", op="audio.analyze", payload=None, kind="request"):
    return {"v": 1, "kind": kind, "id": mid, "reply_to": None,
            "operation": op, "payload": {"frames": 512} if payload is None else payload}


class AdmissionTests(unittest.TestCase):
    def setUp(self):
        self.gate = Admission((Rule("audio.analyze", (Field("frames", "integer", 16, 4096),), 2),
                               Rule("forge.describe", (), 1)), total_limit=2)

    def test_deny_and_quota(self):
        for msg in (request(op="forge.build"), request(payload={"frames": True}),
                    request(payload={"frames": 8192}), request(payload={"frames": 512, "path": "private"}),
                    request(kind="event")):
            with self.assertRaises(RelayError):
                self.gate.admit(msg)
        self.assertEqual(self.gate.admit(request()), {"frames": 512})
        with self.assertRaises(RelayError):
            self.gate.admit(request())
        self.assertEqual(self.gate.admit(request("m2")), {"frames": 512})
        with self.assertRaises(RelayError):
            self.gate.admit(request("m3", "forge.describe", {}))

    def test_per_operation_limit_and_copy(self):
        msg = request("r1", "forge.describe", {})
        approved = self.gate.admit(msg)
        approved["new"] = "local only"
        self.assertEqual(msg["payload"], {})
        with self.assertRaises(RelayError):
            self.gate.admit(request("r2", "forge.describe", {}))
        self.assertEqual(self.gate.admit(request()), {"frames": 512})
