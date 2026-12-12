import unittest
from pathlib import Path
from skelllang import SkellLangError
from skelllang.skellenese import vocabulary,lookup,translate,lower_lingo,compile_lingo
from skelllang.codex import compile_codex

ROOT=Path(__file__).resolve().parents[1]
SAMPLE=(ROOT/"examples/SkelleneseLingo.skell").read_text(encoding="utf-8")

class SkelleneseTests(unittest.TestCase):
    def test_dictionary_provenance(self):
        v=vocabulary()
        self.assertEqual(v["schema"],"skellenese-lexicon-1")
        keys=[x["word"] for x in v["entries"]]
        self.assertEqual(len(keys),len(set(keys)))
        self.assertEqual(len(keys),22)
        for entry in v["entries"]:
            if entry["status"]!="proposed":
                self.assertIn(entry["source"],v["sources"])
            self.assertTrue(entry["pronunciation"] and entry["credit"])
        self.assertEqual(lookup("SKELLYNEM")["status"],"attested")
        self.assertEqual(lookup("nem")["status"],"proposed")

    def test_grammar(self):
        for subject in ("ske","nem","yu"):
            for aspect in ("","va ","thru ","awhyl "):
                for negative in ("","na "):
                    for verb in ("ru","luma","reva"):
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
