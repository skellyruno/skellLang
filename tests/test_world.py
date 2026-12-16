import unittest
from skelllang import SkellLangError
from skelllang.world import world,Cultivator,ascend,spend_for_technique,rest

class WorldTests(unittest.TestCase):
    def test_continuity_and_provenance(self):
        w=world()
        self.assertEqual(w["status"],"draft")
        self.assertEqual(w["continuity"]["era"],"renaissance")
        self.assertEqual(len(w["places"]),8)
        for field in ("places","groups"):
            ids=[x["id"] for x in w[field]]
            self.assertEqual(len(ids),len(set(ids)))
        self.assertTrue(all("artist-reported" in x["evidence"] for x in w["music_motifs"]))
        groups={x["id"] for x in w["groups"]}
        self.assertTrue(all(t["school"] in groups for t in w["power"]["techniques"]))
        for t in w["power"]["techniques"]:
            self.assertTrue(0<=t["min_realm"]<7)
            self.assertEqual(len(t["cost"]),3)
            self.assertTrue(all(type(v) is int and 0<=v<=100 for v in t["cost"]))

    def test_all_63_levels_and_trial(self):
        s=Cultivator()
        for level in range(1,64):
            self.assertEqual(s.level,level)
            if level<63:
                if s.step==9:
                    with self.assertRaises(SkellLangError): ascend(s,100,False)
                s=ascend(s,100,True)
        with self.assertRaises(SkellLangError): ascend(s,100,True)
        with self.assertRaises(SkellLangError): ascend(Cultivator(),99,True)

    def test_costs_and_fail_closed(self):
        s=Cultivator(realm=3)
        after=spend_for_technique(s,"echo-raising")
        self.assertEqual((after.marrow,after.resonance,after.anchor),(70,80,85))
        self.assertEqual(rest(after),s)
        self.assertEqual(s.marrow,100)
        for state,key in [(Cultivator(),"echo-raising"),(Cultivator(realm=3,anchor=0),"echo-raising"),
                          (Cultivator(realm=4),"veil-step"),(Cultivator(realm=6),"new-era")]:
            with self.assertRaises(SkellLangError): spend_for_technique(state,key)
        self.assertEqual(spend_for_technique(Cultivator(realm=4),"veil-step",True).anchor,80)
        for kw in ({"realm":7},{"step":0},{"marrow":-1},{"anchor":True}):
            with self.assertRaises(SkellLangError): Cultivator(**kw)

    def test_r8_pulse_and_legacy_compatibility(self):
        s=Cultivator(marrow=50)
        self.assertEqual(s.pulse,50)
        self.assertEqual(rest(s).pulse,100)
        self.assertEqual(world()["power"]["resources"][0]["display_name"],"Pulse")
        self.assertEqual(world()["power"]["resources"][0]["id"],"marrow")

    def test_rescue_requires_discovery_route_and_consent(self):
        from skelllang.world import Rescue,reach_refuge
        for d in (False,True):
            for p in (False,True):
                for c in (False,True):
                    if not d and (p or c):
                        with self.assertRaises(SkellLangError): Rescue(d,p,c)
                        continue
                    s=Rescue(d,p,c)
                    if d and p and c:
                        done=reach_refuge(s)
                        self.assertTrue(done.at_refuge)
                        self.assertFalse(s.at_refuge)
                        self.assertEqual(reach_refuge(done),done)
                    else:
                        with self.assertRaises(SkellLangError): reach_refuge(s)
        with self.assertRaises(SkellLangError): Rescue(at_refuge=True)

    def test_r8_lore_identity_and_separation(self):
        w=world()
        self.assertEqual(len(w["peoples"]),6)
        self.assertEqual(len({x["id"] for x in w["peoples"]}),6)
        self.assertEqual(len({x["id"] for x in w["story_arcs"]}),5)
        self.assertTrue(any(x["id"]=="hollow-crown" for x in w["groups"]))
        self.assertTrue(any(x["id"]=="living-dead" for x in w["groups"]))
        self.assertIn("personal name",next(x for x in w["music_motifs"] if x["title"]=="Luh Ru")["motif"])
