import unittest
import xml.etree.ElementTree as ET
from skelllang import SkellLangError
from skelllang.glyphs import ALPHABET, SEALS, encode,decode,letter_path,svg
class GlyphTests(unittest.TestCase):
    def test_round_trip(self):
        for s in ("Skell va runa!","Runo 1",ALPHABET,ALPHABET.lower()," .,!?:'-/"):
            self.assertEqual(decode(encode(s)),s)
        self.assertEqual(len(set(map(letter_path,ALPHABET))),36)
        self.assertEqual(len(SEALS),7)
    def test_svg_accessibility(self):
        root=ET.fromstring(svg("Skell va runa!"))
        self.assertEqual(root.attrib["aria-label"],"Skell va runa!")
        self.assertEqual(len(root.findall("{http://www.w3.org/2000/svg}path")),11)
    def test_reject(self):
        for s in ("<script>","🩻","x"*161):
            with self.assertRaises(SkellLangError):encode(s)
        for s in ("U00","L30","P99","U١١","U-1","Q01"):
            with self.assertRaises(SkellLangError):decode(s)
