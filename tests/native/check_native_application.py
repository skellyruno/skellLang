"""Build actual applications through the standalone driver, including paths with spaces."""
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path
def main():
    compiler=Path(sys.argv[1]).resolve()
    clang=shutil.which("clang")
    if not clang:raise RuntimeError("Clang required")
    with tempfile.TemporaryDirectory(prefix="skell app ") as d:
        p=Path(d)
        source=p/"program.skell"
        exe=p/("program.exe" if os.name=="nt" else "program")
        def write(expr):
            source.write_text("skelly rune 2\nskell recipe main yields number\nskell return "+expr+"\nskell end\nreveal main\nawaken\n",encoding="ascii")
        write("when 2 + 3 == 5 then 6 * 7 otherwise 1 / 0")
        args=[str(compiler),"build",str(source),str(exe),"--clang",str(Path(clang).absolute())]
        subprocess.run(args,check=True,timeout=90)
        assert subprocess.run([str(exe)],timeout=10).returncode==42
        before=exe.read_bytes()
        assert subprocess.run(args,capture_output=True,timeout=10).returncode!=0
        assert exe.read_bytes()==before
        exe.unlink()
        write("1.5")
        subprocess.run(args,check=True,timeout=90)
        assert subprocess.run([str(exe)],capture_output=True,timeout=10).returncode!=0
        exe.unlink()
        write("0")
        subprocess.run(args+["--no-opt"],check=True,timeout=90)
        assert subprocess.run([str(exe)],timeout=10).returncode==0
        assert not list(p.glob(".skell-build-*"))
        print("PASS: native application build, exit status, traps, exclusive output and cleanup")
if __name__=="__main__":main()
