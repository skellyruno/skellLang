from html.parser import HTMLParser
from pathlib import Path
import sys
class Page(HTMLParser):
    def __init__(self):
        super().__init__();self.links=[];self.h1=0;self.scripts=0
    def handle_starttag(self,tag,attrs):
        attrs=dict(attrs)
        if tag=="a":self.links.append(attrs["href"])
        if tag=="h1":self.h1+=1
        if tag=="script":self.scripts+=1
def main():
    root=Path(sys.argv[1])
    assert {p.name for p in root.iterdir()}=={"index.html","plugins.html","language.html","site.css"}
    for file in root.glob("*.html"):
        page=Page();page.feed(file.read_text(encoding="utf-8"))
        assert page.h1==1 and not page.scripts
        for link in page.links:
            if not link.startswith(("#","https://")):assert (root/link).is_file()
    print("PASS: generated multi-page site, valid local routes and no JavaScript dependency")
if __name__=="__main__":main()
