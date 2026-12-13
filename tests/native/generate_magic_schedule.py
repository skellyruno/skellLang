import sys
from pathlib import Path
from skelllang.rune_ir import parse,verify
from skelllang.rune_magic import emit
m=verify(parse(Path(sys.argv[1]).read_text(encoding="utf-8")))
for path,mode in ((sys.argv[2],True),(sys.argv[3],False),(sys.argv[4],None)):
    with open(path,"x",encoding="utf-8",newline="\n") as f:f.write(emit(m,scheduled=mode))
