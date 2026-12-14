"""Build plaintext Codex programs into a console executable or static web app.

Uses a trusted local CMake/C++ toolchain for native builds. Generated native
source exists in a temporary directory during the build; this is not a Cipher
path. No network dependency downloads or execution of the resulting program.
"""
from __future__ import annotations
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
from . import SkellLangError
from .codex import compile_codex
from .native_controls import read_source
from .relic import directory_resolver

CMAKE="""cmake_minimum_required(VERSION 3.16)
project(SkellApp LANGUAGES CXX)
find_package(Threads REQUIRED)
add_executable(skelly_app program.cpp)
target_compile_features(skelly_app PRIVATE cxx_std_17)
target_link_libraries(skelly_app PRIVATE Threads::Threads)
if(MSVC)
  target_compile_options(skelly_app PRIVATE /fp:strict)
else()
  target_compile_options(skelly_app PRIVATE -fno-fast-math -ffp-contract=off)
endif()
set_target_properties(skelly_app PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/out"
  RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/out")
"""
HTML="""<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>SkellLang application</title></head>
<body><main><h1>SkellLang application</h1><button id="run" type="button">Run</button>
<pre id="output" aria-live="polite"></pre></main><script type="module" src="./runner.mjs"></script></body></html>
"""
RUNNER="""import { awaken } from './app.mjs';
const output = document.getElementById('output');
document.getElementById('run').addEventListener('click', () => {
  output.textContent = '';
  const parts = [];
  try { awaken(value => { parts.push(String(value) + '\\n'); }); }
  catch (_) { parts.push('Program failed.\\n'); }
  output.textContent = parts.join('');
});
"""

def web_files(source,relics=None):
    compiled=compile_codex(source,"web",relics)
    return {"index.html":HTML,"runner.mjs":RUNNER,"app.mjs":compiled,
            "manifest.json":json.dumps({"schema":"skelly-app-1","target":"web",
                 "module_sha256":hashlib.sha256(compiled.encode("utf-8")).hexdigest(),
                 "entry":"index.html"},indent=2,sort_keys=True)+"\n"}

def build_web(source,output,relics=None):
    files=web_files(source,relics)
    output=Path(output)
    output.mkdir()
    for name,data in files.items():
        with (output/name).open("x",encoding="utf-8",newline="\n") as f:f.write(data)

def build_native(source,output,relics=None,cmake=None,*,compiler=None):
    if compiler is not None and cmake is not None:
        raise SkellLangError("Choose either a direct C++ compiler or CMake")
    output=Path(output)
    if output.exists() or output.is_symlink():raise SkellLangError("output already exists")
    if not output.parent.is_dir():raise SkellLangError("output parent must exist")
    if os.name=="nt" and output.suffix.lower()!=".exe":raise SkellLangError("Windows native output must end in .exe")
    compiled=compile_codex(source,"cpp",relics)
    tool=shutil.which(compiler if compiler is not None else (cmake or "cmake"))
    if not tool:raise SkellLangError("a trusted CMake/C++ toolchain is required")
    # Keep the driver basename (clang++ may be a symlink to clang).
    tool=os.path.abspath(tool)
    with tempfile.TemporaryDirectory(prefix="skell-app-") as tmp:
        root=Path(tmp)
        (root/"program.cpp").write_text(compiled,encoding="utf-8",newline="\n")
        if compiler is not None:
            executable=root/("skelly_app.exe" if os.name=="nt" else "skelly_app")
            commands=([tool,"-std=c++17","-O3","-DNDEBUG","-fno-fast-math",
                       "-ffp-contract=off","-pthread",str(root/"program.cpp"),
                       "-o",str(executable)],)
        else:
            (root/"CMakeLists.txt").write_text(CMAKE,encoding="utf-8",newline="\n")
            build=root/"build"
            executable=build/"out"/("skelly_app.exe" if os.name=="nt" else "skelly_app")
            commands=([tool,"-S",str(root),"-B",str(build),"-DCMAKE_BUILD_TYPE=Release"],
                      [tool,"--build",str(build),"--config","Release","--parallel","2"])
        for command in commands:
            try:
                r=subprocess.run(command,cwd=root,capture_output=True,timeout=180,check=False)
            except subprocess.TimeoutExpired:
                raise SkellLangError("native toolchain timed out") from None
            if r.returncode:
                raise SkellLangError("native toolchain failed; use the Codex C++ target for local diagnostics")
        if not executable.is_file():raise SkellLangError("native compiler did not produce an executable")
        with executable.open("rb") as src,output.open("xb") as dst:
            shutil.copyfileobj(src,dst)
        if os.name!="nt":output.chmod(0o700)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("target",choices=("native","web"))
    p.add_argument("source",type=Path)
    p.add_argument("output",type=Path)
    p.add_argument("--relic-root",type=Path)
    tools=p.add_mutually_exclusive_group()
    tools.add_argument("--cmake",help="Explicit trusted CMake executable")
    tools.add_argument("--compiler",help="Explicit trusted GCC/Clang-compatible C++ driver; skip CMake")
    a=p.parse_args()
    try:
        source=read_source(a.source)
        resolver=directory_resolver(a.relic_root) if a.relic_root else None
        if a.target=="native":build_native(source,a.output,resolver,a.cmake,compiler=a.compiler)
        elif a.compiler is not None or a.cmake is not None:raise SkellLangError("Native toolchain options require the native target")
        else:build_web(source,a.output,resolver)
    except (SkellLangError,OSError,UnicodeError) as e:p.exit(1,f"Skell App: {e}\n")
if __name__=="__main__":main()
