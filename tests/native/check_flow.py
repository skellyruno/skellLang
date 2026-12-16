import subprocess
import sys
from pathlib import Path

result=subprocess.run([sys.argv[1]],capture_output=True,timeout=10)
expected="SKELLY LIVES\n55\n🩻\n".encode("utf-8")
assert result.returncode==0, result.stderr
assert result.stdout.replace(b"\r\n",b"\n")==expected,result.stdout
print("PASS: native control flow, typed data and UTF-8")
