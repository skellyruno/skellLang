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
        self.assertEqual(len(keys),66)
        for entry in v["entries"]:
            if entry["status"] not in ("proposed","owner-approved"):
                self.assertIn(entry["source"],v["sources"])
            self.assertTrue(entry["pronunciation"] and entry["credit"])
        self.assertEqual(lookup("SKELLYNEM")["status"],"attested")
        self.assertEqual(lookup("nem")["status"],"proposed")

    def test_grammar(self):
        for subject in ("skell","skel","ske","nem","yu","skella"):
            for aspect in ("","va ","thru ","awhyl "):
                for negative in ("","na "):
                    for verb in ("ru","luma","reva","runer","runa","rena","awaken","mend","carve","renem","viva","sava","vera"):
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
        self.assertEqual(lookup("Skel")["word"],"skell")
        self.assertEqual(lookup("ske"),lookup("skel"))
        self.assertEqual(lookup("Kult/ture")["word"],"kultur")
        self.assertEqual(translate("Skel va rena!"),"I will renew myself!")
        self.assertEqual(translate("Nem thru rena."),"We have renewed ourselves.")
        self.assertEqual(translate("Yu na awaken?"),"Do you not awaken?")
        self.assertEqual(translate("Skel thru reva."),translate("Ske thru reva."))
        c=canon()
        self.assertEqual(c["owner_decisions"]["first_person"],"skell")
        ids=[p["id"] for p in c["pillars"]]
        self.assertEqual(len(ids),len(set(ids)))
        self.assertTrue(all(lookup(p["id"]) for p in c["pillars"]))
        self.assertEqual(len(c["catalog"]),12)
        names=[e["word"] for e in vocabulary()["entries"]]
        aliases=[a for e in vocabulary()["entries"] for a in e.get("aliases",[])]
        self.assertFalse(set(names)&set(aliases))
        self.assertEqual(len(aliases),len(set(aliases)))

    def test_r3_renewal_and_myth(self):
        self.assertEqual(lookup("skell"),lookup("ske"))
        self.assertEqual(lookup("runa"),lookup("rena"))
        self.assertEqual(translate("Skell va runa!"),"I will renew myself!")
        self.assertEqual(translate("Nem thru runa."),"We have renewed ourselves.")
        self.assertEqual(translate("Skella va runa."),"They will renew themselves.")
        self.assertEqual(translate("Skell va runa."),translate("Skel va rena."))
        self.assertEqual(translate("Skell vera?"),"Do I seek truth?")
        self.assertEqual(canon()["mythology"]["character"]["name"],"Skellyruno")
        self.assertEqual(len(canon()["mythology"]["eras"]),5)
        with self.assertRaises(SkellLangError): translate("Skell va runo.")

    def test_r4_kinship_renewal_and_search(self):
        self.assertEqual(lookup("skell")["pos"],"pronoun / noun / address")
        self.assertEqual(translate("Skell wit skell."),"I am with my companion.")
        self.assertEqual(translate("Skell wit skell va runer!"),"I and my companion will renew ourselves!")
        self.assertEqual(translate("Skell va runer."),translate("Skell va runa."))
        self.assertEqual(translate("Skell va seek mi runo."),"I will seek my Runo.")
        self.assertEqual(translate("Nem va seek nem runos."),"We will seek our Runos.")
        self.assertEqual(translate("Nem thru seek nem runos."),"We have sought our Runos.")
        self.assertEqual(translate("Skell na seek mi runo?"),"Do I not seek my Runo?")
        self.assertEqual(lookup("runos")["status"],"proposed")
        self.assertIn("Artist self-report",lookup("skellyrunos")["credit"])
        self.assertEqual(canon()["mythology"]["mystery"]["name"],"The Search for the Runos")
        for bad in ("Nem wit skell.", "Skell wit runo va runer.", "Skell va seek.", "Skell va seek mi bone.", "Skell va runer mi runo."):
            with self.assertRaises(SkellLangError): translate(bad)

    def test_r5_relic_network_and_word_family(self):
        from skelllang.glyphs import SEALS
        c=canon()
        network=c["relic_network"]
        self.assertEqual(network["status"],"draft")
        ids=[x["id"] for x in network["relics"]]
        self.assertEqual(len(ids),len(set(ids)))
        self.assertTrue(all(x["seal"] in SEALS and x["asset_status"]=="not inspected" and x["status"]=="proposed" for x in network["relics"]))
        channels=[x["id"] for x in network["channels"]]
        self.assertEqual(len(channels),len(set(channels)))
        self.assertTrue({"music","plugins","websites","underground","book","motion","language"} <= set(channels))
        self.assertEqual(c["word_family"]["root"],"ru")
        self.assertEqual(translate("Skell va ru."),"I will move forward.")
        self.assertEqual(translate("Skell va runer."),"I will renew myself.")
        with self.assertRaises(SkellLangError): translate("Skell va runeir.")

    def test_r8_ru_name_and_verb(self):
        self.assertEqual(lookup("Ru")["pos"],"verb / proper name")
        self.assertEqual(translate("Skell va ru."),"I will move forward.")
        self.assertEqual(lookup("skellyvision")["status"],"proposed")
