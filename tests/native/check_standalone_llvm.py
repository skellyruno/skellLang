"""Build and run independently generated checked LLVM output using Clang."""
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

def main():
    compiler=Path(sys.argv[1]).resolve()
    root=Path(__file__).resolve().parents[2]
    clang=shutil.which("clang++")
    if not clang:raise RuntimeError("Clang++ required for native machine-code tests")
    with tempfile.TemporaryDirectory() as d:
        work=Path(d)
        for optimize in (False,True):
            for name in ("RuneAudio","RuneFlash"):
                dest=work/(name+".ll")
                subprocess.run([str(compiler),"compile",str(root/"examples"/(name+".skell")),str(dest)]+([] if optimize else ["--no-opt"]),check=True,timeout=20)
            exe=work/("checked.exe" if os.name=="nt" else "checked")
            if os.name=="nt":
                # Use Clang for LLVM objects and the installed MSVC toolchain
                # for the C++ test harness, avoiding incompatible STL headers.
                for name in ("RuneAudio","RuneFlash"):
                    subprocess.run([clang,"-O3","-c",str(work/(name+".ll")),"-o",str(work/(name+".obj"))],check=True,timeout=60)
                project=work/"harness"
                project.mkdir()
                (project/"CMakeLists.txt").write_text(
                    'cmake_minimum_required(VERSION 3.16)\nproject(Checked LANGUAGES CXX)\n'
                    'add_executable(checked "'+(root/"tests/native/standalone_llvm.cpp").as_posix()+'" "'+(work/"RuneAudio.obj").as_posix()+'" "'+(work/"RuneFlash.obj").as_posix()+'")\n'
                    'target_compile_options(checked PRIVATE /fp:strict)\n',encoding="utf-8")
                subprocess.run(["cmake","-S",str(project),"-B",str(project/"build")],check=True,timeout=90)
                subprocess.run(["cmake","--build",str(project/"build"),"--config","Release"],check=True,timeout=90)
                shutil.copy2(project/"build/Release/checked.exe",exe)
                shutil.rmtree(project)
            else:
                subprocess.run([clang,"-O3","-ffp-contract=off",str(work/"RuneAudio.ll"),str(work/"RuneFlash.ll"),str(root/"tests/native/standalone_llvm.cpp"),"-o",str(exe)],check=True,timeout=90)
            subprocess.run([str(exe)],check=True,timeout=20)
            for fault in ("overflow","zero","nan","truth","root","eager"):
                r=subprocess.run([str(exe),fault],capture_output=True,timeout=20)
                if r.returncode==0:raise AssertionError("missing native trap: "+fault)
            print("PASS: all six native fault cases, optimized="+str(optimize),flush=True)
            for name in ("RuneAudio","RuneFlash"):(work/(name+".ll")).unlink()
            exe.unlink()

if __name__=="__main__":main()
