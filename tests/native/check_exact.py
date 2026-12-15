import os,shutil,subprocess,sys,tempfile
from pathlib import Path
def main():
    compiler=Path(sys.argv[1]).resolve()
    root=Path(__file__).resolve().parents[2]
    clang=shutil.which("clang++")
    if not clang:raise RuntimeError("clang++ required")
    with tempfile.TemporaryDirectory() as d:
        p=Path(d)
        for opt in (True,False):
            objects=[]
            for name in ("words64","words128","foreignword"):
                ir=p/(name+".ll")
                subprocess.run([str(compiler),"compile",str(root/"examples/collections"/(name+".skell")),str(ir)]+([] if opt else ["--no-opt"]),check=True,timeout=30)
                obj=p/(name+".obj" if os.name=="nt" else name+".o")
                subprocess.run([clang,"-O3" if opt else "-O0","-c",str(ir),"-o",str(obj)],check=True,timeout=60)
                objects.append(obj)
            exe=p/"exact.exe"
            if os.name=="nt":
                project=p/"harness";project.mkdir()
                (project/"CMakeLists.txt").write_text('cmake_minimum_required(VERSION 3.16)\nproject(Exact LANGUAGES CXX)\nadd_executable(exact "'+(root/"tests/native/exact.cpp").as_posix()+'" '+' '.join('"'+x.as_posix()+'"' for x in objects)+')\n',encoding="utf-8")
                subprocess.run(["cmake","-S",str(project),"-B",str(project/"build")],check=True,timeout=90)
                subprocess.run(["cmake","--build",str(project/"build"),"--config","Release"],check=True,timeout=90)
                shutil.copy2(project/"build/Release/exact.exe",exe);shutil.rmtree(project)
            else:subprocess.run([clang,"-std=c++17","-O3",str(root/"tests/native/exact.cpp"),*map(str,objects),"-lm","-o",str(exe)],check=True,timeout=90)
            subprocess.run([str(exe)],check=True,timeout=20,cwd=p)
            for fault in ("div","rem","pack"):
                result=subprocess.run([str(exe),fault],capture_output=True,timeout=10,cwd=p)
                if result.returncode in (0,3):raise AssertionError("missing exact arithmetic trap")
            for f in list(p.glob("*.ll"))+objects+[exe]:f.unlink()
if __name__=="__main__":main()
