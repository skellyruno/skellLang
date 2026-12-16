"""Check a relocated standalone compiler with no repository-relative inputs."""
from hashlib import sha256
from pathlib import Path
import json
import shutil
import subprocess
import sys
import tempfile


def smoke(binary):
    with tempfile.TemporaryDirectory(prefix='Skell release ') as directory:
        root = Path(directory)
        exe = shutil.copy2(binary, root / binary.name)
        source = root / 'example.skell'
        source.write_text("""skelly rune 2
skell recipe step with x as number yields number
skell return x*x+1
skell end
reveal step
awaken
""", encoding='ascii')

        def compile_to(output, success=True):
            run = subprocess.run([exe, 'compile', source, output], cwd=root,
                                 capture_output=True, timeout=15)
            if (run.returncode == 0) != success:
                raise RuntimeError((run.returncode, run.stderr[:200]))

        result = {'compiler_sha256': sha256(exe.read_bytes()).hexdigest()}
        for suffix in ('.wasm', '.ll'):
            out = root / ('one' + suffix)
            second = root / ('two' + suffix)
            compile_to(out)
            compile_to(second)
            data = out.read_bytes()
            if not data or second.read_bytes() != data:
                raise RuntimeError('inconsistent emission')
            out.write_bytes(b'preserve existing user data')
            compile_to(out, False)
            if out.read_bytes() != b'preserve existing user data':
                raise RuntimeError('overwritten output')
            result[suffix] = sha256(data).hexdigest()
        subprocess.run(['node', '-e', """
const bytes = require('fs').readFileSync('two.wasm');
const {step} = new WebAssembly.Instance(new WebAssembly.Module(bytes)).exports;
for (let i = -512; i <= 512; ++i) if (step(i) !== i*i+1) throw Error('wrong result');
"""], cwd=root, check=True, timeout=15)
        source = source.rename(root / 'example.skellenc')
        rejected = root / 'rejected.wasm'
        compile_to(rejected, False)
        if rejected.exists():
            raise RuntimeError('encrypted extension produced plaintext output')
        print(json.dumps(result, sort_keys=True))


if __name__ == '__main__':
    smoke(Path(sys.argv[1]).resolve(strict=True))
