import unittest
from pathlib import Path
from skelllang import SkellLangError
from skelllang.skellenese import vocabulary,lookup,translate,lower_lingo,compile_lingo,canon
from skelllang.codex import compile_codex

ROOT=Path(__file__).resolve().parents[1]
SAMPLE=(ROOT/"examples/SkelleneseLingo.skell").read_text(encoding="utf-8")

class SkelleneseTests(unittest.TestCase):
    def test_dictionary_provenance(self):
        v=vocabulary()
        self.assertEqual(v["schema"],"skellenese-lexicon-1")
        keys=[x["word"] for x in v["entries"]]
        self.assertEqual(len(keys),len(set(keys)))
        self.assertEqual(len(keys),39)
        for entry in v["entries"]:
            if entry["status"] not in ("proposed","owner-approved"):
                self.assertIn(entry["source"],v["sources"])
            self.assertTrue(entry["pronunciation"] and entry["credit"])
        self.assertEqual(lookup("SKELLYNEM")["status"],"attested")
        self.assertEqual(lookup("nem")["status"],"proposed")

    def test_grammar(self):
        for subject in ("skel","ske","nem","yu"):
            for aspect in ("","va ","thru ","awhyl "):
                for negative in ("","na "):
                    for verb in ("ru","luma","reva","rena","awaken","mend","carve"):
                        for punctuation in ("","!","!!","?"):
                            self.assertTrue(translate(f"{subject} {aspect}{negative}{verb}{punctuation}"))
        self.assertEqual(translate("Nem va ru!"),"We will move forward!")
        self.assertEqual(translate("Ske thru reva."),"I have returned.")
        self.assertEqual(translate("Yu na luma?"),"Do you not shine?")
        for bad in ("nem go","ru nem","nem na va ru","nem ru; print(1)","ske ru ???","unknown ru"):
            with self.assertRaises(SkellLangError): translate(bad)

    def test_lingo_parity(self):
        canonical=SAMPLE.replace("skelly lingo 1","skelly codex 2").replace("skell recipe ","skell function ").replace("skell timeloop ","skell repeat ")
        for target in ("cpp","web"):
            self.assertEqual(compile_lingo(SAMPLE,target),compile_codex(canonical,target))
        with self.assertRaises(SkellLangError): compile_codex(SAMPLE)
        self.assertIn('skell print "skell recipe test"',lower_lingo(SAMPLE.replace('skell print "Skellynem"','skell print "skell recipe test"')))
        with self.assertRaises(SkellLangError): compile_lingo(SAMPLE.replace("timeloop 3","timeloop 10001"))

    def test_r2_canon_and_legacy_alias(self):
        self.assertEqual(lookup("Skel")["word"],"skel")
        self.assertEqual(lookup("ske"),lookup("skel"))
        self.assertEqual(lookup("Kult/ture")["word"],"kultur")
        self.assertEqual(translate("Skel va rena!"),"I will renew myself!")
        self.assertEqual(translate("Nem thru rena."),"We have renewed ourselves.")
        self.assertEqual(translate("Yu na awaken?"),"Do you not awaken?")
        self.assertEqual(translate("Skel thru reva."),translate("Ske thru reva."))
        c=canon()
        self.assertEqual(c["owner_decisions"]["first_person"],"skel")
        ids=[p["id"] for p in c["pillars"]]
        self.assertEqual(len(ids),len(set(ids)))
        self.assertTrue(all(lookup(p["id"]) for p in c["pillars"]))
        self.assertEqual(len(c["catalog"]),12)
        names=[e["word"] for e in vocabulary()["entries"]]
        aliases=[a for e in vocabulary()["entries"] for a in e.get("aliases",[])]
        self.assertFalse(set(names)&set(aliases))
        self.assertEqual(len(aliases),len(set(aliases)))
