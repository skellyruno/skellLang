"""Score only completed GitHub Actions steps from one exact SkellLang revision."""
import json
import sys
from pathlib import Path

windows, linux = ('native-codex (' + os + '-latest)' for os in ('windows', 'ubuntu'))
native = [windows, linux]
web = ['web-codex']
python = [f'python ({os}-latest, {v})' for os in ('windows', 'ubuntu') for v in ('3.10', '3.13')]
pq = [f'post-quantum ({os}-latest)' for os in ('windows', 'ubuntu')]

# Each row within an area has equal weight. Empty job lists reserve unearned
# points for gates without an automated evidence source.
criteria = {
    'compiler': (20, [
        (native, 'Test standalone native frontend'),
        (native, 'Standalone native machine code and trap parity'),
        (web, 'Standalone compiler execution parity'),
        (python, 'Legacy compiler smoke test')]),
    'runtime': (20, [
        (native, 'Native heap ownership and allocation qualification'),
        ([linux], 'Verify prepared tensor execution and qualified synthesis exports'),
        ([linux], 'Verify cached emission and unary collection benchmarks'),
        ([], 'Two pinned runs within 10% of fastest checked native on all frozen sizes and mixed counts')]),
    'discovery': (15, [
        ([linux], 'Qualify exact nonlinear orbit synthesis in both generated backends'),
        ([linux], 'Qualify nonunit congruence discovery and four-method search'),
        ([linux], 'Qualify geometric residuals in native and Wasm')]),
    'reliability': (15, [
        (python, 'Compiler and cryptographic regression tests'),
        (pq, 'Require provider and run ML-KEM qualification'),
        ([], 'Independent recovery and malformed-input audit with zero unresolved critical findings')]),
    'tools': (10, [
        (native, 'Standalone application generation'),
        (native, 'Relocated standalone compiler smoke')]),
    'interop': (10, [
        (native, 'Exact native integer and foreign ABI qualification'),
        ([linux], 'Native C Rust and Python interoperability')]),
    'documentation': (5, [
        (['release-replay'], 'Independent clean checkout replay of documented release and benchmark commands')]),
    'integration': (5, [
        (python, 'Check output parity with original parser'),
        (web, 'Execute generated WGSL with a software Vulkan adapter')]),
}


def score(jobs, sha):
    if not jobs or len(sha) != 40 or any(j['head_sha'] != sha for j in jobs):
        raise ValueError('missing or mismatched revision')
    passed = {(j['name'], s['name']) for j in jobs if j['conclusion'] == 'success'
              for s in j['steps'] if s['conclusion'] == 'success'}
    points, missing = {}, []
    for area, (weight, gates) in criteria.items():
        failures = [step for names, step in gates if not names or
                    any((name, step) not in passed for name in names)]
        missing.extend(failures)
        points[area] = weight * (len(gates) - len(failures)) / len(gates)
    return dict(revision=sha, points=points, total=sum(points.values()), missing=missing,
                ci_failed_or_pending=any(j['conclusion'] != 'success' for j in jobs),
                release_authorized=False)


if __name__ == '__main__':
    print(json.dumps(score(json.loads(Path(sys.argv[1]).read_text(encoding='utf-8-sig')),
                           sys.argv[2]), indent=2))
