"""Offline verification of the public Wycheproof AES-GCM test corpus.
Supply the upstream JSON file; no network, private keys or secret inputs.
"""
import argparse
import hashlib
import json
from pathlib import Path

PIN = "223f53cad33d78013ed635d94889836c036e1d58"


def qualify(path):
    from cryptography.hazmat.primitives.ciphers.aead import AESGCM
    from cryptography.exceptions import InvalidTag
    with Path(path).open("rb") as stream:
        data = stream.read(2 * 1024 * 1024 + 1)
    if len(data) > 2 * 1024 * 1024:
        raise ValueError("corpus exceeds limit")
    if hashlib.sha1(b"blob " + str(len(data)).encode() + b"\0" + data).hexdigest() != PIN:
        raise ValueError("unexpected corpus revision")
    corpus = json.loads(data)
    if corpus["algorithm"] != "AES-GCM":
        raise ValueError("wrong corpus")
    group = [g for g in corpus["testGroups"] if (g["keySize"],g["ivSize"],g["tagSize"]) == (256,96,128)]
    if len(group) != 1 or len(group[0]["tests"]) != 66:
        raise ValueError("unexpected profile")
    counts = {"valid":0,"invalid":0}
    for row in group[0]["tests"]:
        key,nonce,aad,msg,ct,tag = (bytes.fromhex(row[field]) for field in ("key","iv","aad","msg","ct","tag"))
        cipher = AESGCM(key)
        expected = row["result"]
        if expected == "valid":
            if cipher.encrypt(nonce,msg,aad) != ct + tag or cipher.decrypt(nonce,ct+tag,aad) != msg:
                raise ValueError("known-answer failure: " + str(row["tcId"]))
        elif expected == "invalid":
            try:
                cipher.decrypt(nonce,ct+tag,aad)
            except InvalidTag:
                pass
            else:
                raise ValueError("unexpected authentication success: " + str(row["tcId"]))
        else:
            raise ValueError("unrecognized expected result")
        counts[expected] += 1
    if counts != {"valid":39,"invalid":27}:
        raise ValueError("unexpected vector coverage")
    return {"upstream_git_blob":PIN,"passed":counts,"scope":"AES-GCM primitive; not full SkellCipher qualification"}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("corpus",type=Path)
    print(json.dumps(qualify(parser.parse_args().corpus),sort_keys=True))
