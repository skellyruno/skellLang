import subprocess
import sys
result=subprocess.run([sys.argv[1]],capture_output=True,text=True,timeout=10)
assert result.returncode==0, result.stderr
assert result.stdout.splitlines()==["SIGNAL: SKELLY","880","true"], result.stdout
print("PASS: compiled Codex skeleton, typed functions and print")
