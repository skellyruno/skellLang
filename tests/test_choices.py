import unittest
import shutil
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
from skelllang import SkellLangError
from skelllang.codex import compile_codex


def source(expr):
    return "skelly codex 1\nskell print " + expr + "\nawaken\n"


class Choices(unittest.TestCase):
    @unittest.skipUnless(shutil.which("node"), "Node.js required")
    def test_run(self):
        root = Path(__file__).resolve().parents[1]
        with TemporaryDirectory() as folder:
            def run(path, *options):
                return subprocess.run([sys.executable, "-m", "skelllang.codex", str(path), "--run", *options],
                                      cwd=root, capture_output=True, text=True, timeout=30)
            example = root / "examples/CodexChoices.skell"
            result = run(example)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(result.stdout.splitlines(), ["0", "empty", "3", "7"])
            path = Path(folder) / "fault.skell"
            path.write_text(source("when true then 1 / 0 otherwise 2"))
            fault = run(path)
            self.assertEqual(fault.returncode, 1)
            self.assertIn("division by zero", fault.stderr)
            locked = path.with_suffix(".skellenc")
            locked.write_text(source("1"))
            self.assertNotEqual(run(locked).returncode, 0)
            self.assertEqual(run(example, "--check").returncode, 2)
            self.assertEqual(run(example, "--target", "cpp").returncode, 2)
            self.assertEqual(set(Path(folder).iterdir()), {path, locked})

    def test_nested(self):
        for expr in (
            'when true then "when then otherwise" otherwise "fallback"',
            "when false then false otherwise true",
            "when true then when true then 3 otherwise 9 otherwise 4",
            "when when true then false otherwise true then 3 otherwise 4",
            "(when false then 1 / 0 otherwise 3) + 1",
            "rune.min(when false then 1 otherwise 2, when true then 3 otherwise 4)",
        ):
            for backend in ("cpp", "web"):
                with self.subTest(expr=expr, backend=backend):
                    self.assertIn(" ? ", compile_codex(source(expr), backend))

    def test_invalid(self):
        for expr in (
            "when 1 then 2 otherwise 3",
            "when true then 1 otherwise false",
            "when true then 1 otherwise unknown",
            "when true then 1",
            "when true otherwise 1 then 2",
            "when true then otherwise 2",
            "when false then 1 otherwise",
            "rune.min(when true then 1, 3 otherwise 2)",
        ):
            with self.subTest(expr=expr), self.assertRaises(SkellLangError):
                compile_codex(source(expr))

    def test_legacy_names(self):
        program = "skelly codex 1\nskell let when = 2\nskell let then = 3\nskell print when + then\nawaken"
        self.assertIn("sk_when + sk_then", compile_codex(program))
