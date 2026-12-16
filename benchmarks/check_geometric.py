"""Verify full round coverage and stable cross-compiler numerical checksums."""
import csv
import math
from pathlib import Path
import sys


def validate(path):
    with path.open(encoding='ascii', newline='') as f:
        rows = list(csv.DictReader(f))
    names = {'prior', 'scalar', 'table', 'cpp_power', 'cpp_lookup'}
    expected = {(str(n), str(i), name) for n in (1, 16, 1024, 1048576, 4294967295, 0)
                for i in range(11) for name in names}
    checksums = {}
    for row in rows:
        expected.remove((row['steps'], row['round'], row['backend']))
        ns = float(row['ns_per_call'])
        if not math.isfinite(ns) or ns <= 0:
            raise ValueError('invalid timing')
        # std::shuffle consumes different numbers of draws across C++ libraries.
        key = row['steps']
        if checksums.setdefault(key, row['checksum']) != row['checksum']:
            raise ValueError('inconsistent result')
    if expected:
        raise ValueError('incomplete measurement set')
    return checksums


if __name__ == '__main__':
    if validate(Path(sys.argv[1])) != validate(Path(__file__).with_name('geometric_run1.csv')):
        raise ValueError('replay checksum mismatch')
