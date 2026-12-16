import os,shutil,subprocess,sys,tempfile
from pathlib import Path
def main():
    compiler=Path(sys.argv[1]).resolve()
    root=Path(__file__).resolve().parents[2]
    clang=shutil.which("clang++")
    driver=shutil.which("clang")
    if not clang or not driver:raise RuntimeError("Clang required")
    fixture=root/"examples/collections/heap.skell"
    with tempfile.TemporaryDirectory() as d:
        p=Path(d)
        def call(*args,ok=True):
            result=subprocess.run([str(compiler),*map(str,args)],cwd=p,capture_output=True,text=True,timeout=90)
            if ok and result.returncode!=0:raise RuntimeError(result.stderr)
            if not ok and result.returncode!=1:raise AssertionError(result)
            return result
        call("check",fixture)
        for extension in (".wasm",".mjs"):
            out=p/("reject"+extension)
            call("compile",fixture,out,ok=False)
            assert not out.exists()
        source=fixture.read_text()
        for invalid in (source.replace("allocate count","allocate true",1),
                        source.replace("skell put data at index = x","skell put missing at index = x",1),
                        source.replace("lookup data at index","data[0]",1),
                        source.replace("lookup data at index","data",1),
                        source.replace("skell resize moved to 16","skell resize data to 16"),
                        source.replace("skell resize moved to 16","skell put data at 2 = x"),
                        source.replace("skell return result\nskell end\nskell recipe shrinkzero","skell return length final\nskell end\nskell recipe shrinkzero"),
                        source.replace("skell release final","skell release final\nskell release final"),
                        source.replace("skell let final as numbers = move moved","skell let final as numbers = move data"),
                        source.replace("skell endborrow first\nskell endborrow second","skell endborrow first"),
                        source.replace("skell let a = lookup first at 2","skell put first at 2 = x\nskell let a = lookup first at 2"),
                        source.replace("skell let a = lookup first at 2","skell put data at 2 = x\nskell let a = lookup first at 2"),
                        source.replace("skell endborrow first","skell release data\nskell endborrow first"),
                        source.replace("skell endborrow first","skell let stolen as numbers = move data\nskell endborrow first"),
                        source.replace("skell endborrow first","skell endborrow first\nskell let stale = lookup first at 2"),
                        source.replace("skell endborrow first","skell endborrow first\nskell endborrow first"),
                        source.replace("skell let second as numbers = borrow data","skell let second as numbers = borrow first"),
                        source.replace("skell let moved as text = move label","skell let moved as numbers = move label"),
                        source.replace("skell let view as text = borrow label","skell let view as numbers = borrow label"),
                        source.replace("skell let before = lookup alias at 2","skell let before = lookup data at 2"),
                        source.replace("skell let before = lookup alias at 2","skell let before = length data"),
                        source.replace("skell put alias at 2 = x","skell put data at 2 = x"),
                        source.replace("skell put alias at 2 = x","skell let shared as numbers = borrow data"),
                        source.replace("skell put alias at 2 = x","skell let another as numbers = borrowmut data"),
                        source.replace("skell put alias at 2 = x","skell resize alias to 8"),
                        source.replace("skell let second as numbers = borrow data","skell let second as numbers = borrowmut data"),
                        source.replace("allocate 1024,1024","allocate 1024,1025"),
                        source.replace("skell put grid at row,col","skell put grid at row"),
                        source.replace("skell let alias as tensor = borrowmut grid","skell let alias as numbers = borrowmut grid"),
                        source.replace("skell let moved as tensor = move grid","skell let moved as numbers = move grid"),
                        source.replace("skell endborrow alias\nskell let moved as tensor","skell endborrow alias\nskell resize grid to 4\nskell let moved as tensor"),
                        source.replace("skell scan alias at 1048572","skell scan grid at 1048572"),
                        source.replace("skell let before = cell moved at row,col","skell let before = cell grid at row,col"),
                        source.replace("skell return cell alias at 1,2,3","skell put alias at 1,2,3 = 1\nskell return cell alias at 1,2,3"),
                        source.replace("using scanstep from 1 with 2","using scanstep from 1")):
            bad=p/"bad.skell";bad.write_text(invalid);call("check",bad,ok=False)
        for optimize in (False,True):
            flags=[] if optimize else ["--no-opt"]
            ir=p/("opt.ll" if optimize else "raw.ll")
            call("compile",fixture,ir,*flags)
            exe=p/("opt.exe" if optimize else "raw.exe")
            app=p/("app-opt.exe" if optimize else "app-raw.exe")
            call("build",fixture,app,"--clang",Path(driver).resolve(),*flags)
            assert subprocess.run([str(app)],timeout=20).returncode==42
            wrap=os.name!="nt"
            if os.name=="nt":
                obj=p/"heap.obj"
                subprocess.run([clang,"-O3","-c",str(ir),"-o",str(obj)],check=True,timeout=60)
                project=p/"harness";project.mkdir()
                (project/"CMakeLists.txt").write_text(
                    'cmake_minimum_required(VERSION 3.16)\nproject(Heap LANGUAGES CXX)\n'
                    'add_executable(heap "'+(root/"tests/native/heap.cpp").as_posix()+'" "'+obj.as_posix()+'")\n'
                    'target_compile_options(heap PRIVATE /fp:strict)\n',encoding="utf-8")
                subprocess.run(["cmake","-S",str(project),"-B",str(project/"build")],check=True,timeout=90)
                subprocess.run(["cmake","--build",str(project/"build"),"--config","Release"],check=True,timeout=90)
                shutil.copy2(project/"build/Release/heap.exe",exe);shutil.rmtree(project)
            else:
                # Linker wrappers count actual runtime allocation/free calls.
                # O0 prevents LLVM from legally removing unobservable allocations.
                subprocess.run([clang,"-O0","-ffp-contract=off","-DSKELL_WRAP_ALLOC",
                    str(ir),str(root/"tests/native/heap.cpp"),"-Wl,--wrap=calloc,--wrap=free","-lm","-o",str(exe)],check=True,timeout=90)
            subprocess.run([str(exe)],cwd=p,check=True,timeout=30)
            faults=["negative","fraction","limit","empty","bounds","index","nan","resize","budget","surrogate","text_range","text_fraction","mut_text_surrogate","tensor_axis","tensor_fraction","scan_bounds","scan_fraction","scan_limit"]+(["oom"] if wrap else [])
            for fault in faults:
                code=subprocess.run([str(exe),fault],cwd=p,capture_output=True,timeout=10).returncode
                if code==0 or code==3:raise AssertionError("missing native trap: "+fault)
        if os.name!="nt":
            # Sanitizer qualification of generated native memory access.
            # LLVM IR input does not inherit C/C++ frontend attributes.
            instrumented=p/"sanitized.ll"
            text=(p/"raw.ll").read_text()
            import re
            text=re.sub(r"^(define (?:internal )?(?:double|i32) @sk_[^\n]+?) \{$",r"\1 sanitize_address {",text,flags=re.M)
            instrumented.write_text(text)
            exe=p/"asan"
            subprocess.run([clang,"-O1","-g","-fsanitize=address,undefined","-fno-omit-frame-pointer",
                            str(instrumented),str(root/"tests/native/heap.cpp"),"-lm","-o",str(exe)],check=True,timeout=90)
            subprocess.run([str(exe)],cwd=p,env={**os.environ,"ASAN_OPTIONS":"detect_leaks=1:halt_on_error=1"},check=True,timeout=60)
        print("PASS: native scoped heap, invalid inputs, unsupported target rejection and cleanup")
if __name__=="__main__":main()
