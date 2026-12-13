import json,re,unittest
import xml.etree.ElementTree as ET
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]/"editors"
class EditorPackTests(unittest.TestCase):
    def test_vscode_manifest(self):
        root=ROOT/"vscode"
        p=json.loads((root/"package.json").read_text())
        c=p["contributes"]
        self.assertEqual(c["languages"][0]["extensions"],[".skell"])
        for section,key in (("languages","configuration"),("grammars","path"),("themes","path")):
            for entry in c[section]:
                self.assertTrue((root/entry[key]).is_file())
                json.loads((root/entry[key]).read_text())
        grammar=json.loads((root/c["grammars"][0]["path"]).read_text())
        self.assertEqual(grammar["scopeName"],c["grammars"][0]["scopeName"])
        self.assertEqual(grammar["patterns"][0]["end"],"(?!)")
        # Python supports this starter grammar's regex subset. This is not
        # a replacement for the actual TextMate tokenizer.
        def check(obj):
            if isinstance(obj,dict):
                for k,v in obj.items():
                    if k in ("match","begin","end"):re.compile(v)
                    else:check(v)
            elif isinstance(obj,list):
                for x in obj:check(x)
        check(grammar)
        self.assertIn("no[ \\t]+cap",grammar["repository"]["kult"]["patterns"][0]["match"])
        self.assertNotIn(r"\bcap\b",json.dumps(grammar["repository"]["common"]))
    def test_notepad_udl(self):
        tree=ET.parse(ROOT/"notepadpp"/"skelllang.udl.xml")
        lang=tree.getroot().find("UserLang")
        self.assertEqual(lang.attrib["ext"],"skell")
        self.assertEqual(lang.attrib["udlVersion"],"2.1")
        keywords={x.attrib["name"]:x.text or "" for x in lang.findall("./KeywordLists/Keywords")}
        words=set(" ".join(keywords.get("Keywords"+str(i),"") for i in range(1,9)).split())
        self.assertTrue({"awaken","vault","magic","necromancy","number"}.issubset(words))
        self.assertNotIn("cap",words)
        for s in lang.findall("./Styles/WordsStyle"):
            self.assertRegex(s.attrib["fgColor"],r"^[0-9A-F]{6}$")
            self.assertRegex(s.attrib["bgColor"],r"^[0-9A-F]{6}$")
