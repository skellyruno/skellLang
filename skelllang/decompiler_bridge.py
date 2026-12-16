"""Read-only offline bridge for SkellDecompiler's PE inventory JSON.

Validates byte identity, not the semantic accuracy of third-party reports.
Does not execute, patch, disassemble, or upload input binaries.
"""
import argparse
import hashlib
import json
import re
import stat
from pathlib import Path

MAX_REPORT = 256 * 1024
MAX_BINARY = 512 * 1024 * 1024
SHA = re.compile(r'[0-9a-f]{64}\Z')
HEX = re.compile(r'0x[0-9a-f]{1,16}\Z')


def unique_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError('duplicate JSON field')
        result[key] = value
    return result


def integer(value, maximum):
    if type(value) is not int or not 0 <= value <= maximum:
        raise ValueError('invalid unsigned integer')
    return value


def hexadecimal(value, maximum):
    if not isinstance(value, str) or not HEX.fullmatch(value):
        raise ValueError('invalid hexadecimal field')
    return integer(int(value, 16), maximum)


def regular_file(path, limit):
    path = Path(path)
    if path.is_symlink() or not stat.S_ISREG(path.stat().st_mode):
        raise ValueError('expected a regular non-symlink file')
    if path.stat().st_size > limit:
        raise ValueError('input size exceeds limit')
    return path


def binary_identity(path):
    path = regular_file(path, MAX_BINARY)
    digest = hashlib.sha256()
    total = 0
    with path.open('rb') as stream:
        while block := stream.read(1024 * 1024):
            total += len(block)
            if total > MAX_BINARY:
                raise ValueError('binary size exceeds limit')
            digest.update(block)
    return total, digest.hexdigest()


def import_inventory(report_path, binary_path):
    path = regular_file(report_path, MAX_REPORT)
    with path.open('rb') as stream:
        raw = stream.read(MAX_REPORT + 1)
    if len(raw) > MAX_REPORT:
        raise ValueError('report size exceeds limit')
    data = json.loads(raw, object_pairs_hook=unique_object)
    fields = {'name', 'bytes', 'sha256', 'image_base', 'sections'}
    if not isinstance(data, dict) or set(data) != fields:
        raise ValueError('unsupported inventory schema')
    if not isinstance(data['sha256'], str) or not SHA.fullmatch(data['sha256']):
        raise ValueError('invalid binary fingerprint')
    size = integer(data['bytes'], MAX_BINARY)
    if size == 0 or not isinstance(data['name'], str):
        raise ValueError('invalid inventory identity')
    base = hexadecimal(data['image_base'], (1 << 64) - 1)
    if not isinstance(data['sections'], list) or not 1 <= len(data['sections']) <= 96:
        raise ValueError('invalid section count')
    sections = []
    for section in data['sections']:
        if not isinstance(section, dict) or set(section) != {'name','rva','file_size','virtual_size','executable'}:
            raise ValueError('unsupported section schema')
        if not isinstance(section['name'], str) or len(section['name']) > 8:
            raise ValueError('invalid section name')
        rva = hexadecimal(section['rva'], (1 << 32)-1)
        fs = integer(section['file_size'], size)
        vs = integer(section['virtual_size'], (1 << 32)-1)
        if rva + max(fs, vs) > 1 << 32 or type(section['executable']) is not bool:
            raise ValueError('invalid section range or executable flag')
        # No source names, paths, addresses or code exported by this bridge.
        sections.append((fs, vs, section['executable']))
    actual_size, actual_sha = binary_identity(binary_path)
    if (size, data['sha256']) != (actual_size, actual_sha):
        raise ValueError('binary identity mismatch')
    return {'schema':'skell.inventory-summary.v1', 'identity':'sha256-and-size-match',
            'sha256':actual_sha, 'bytes':actual_size,
            'report_sha256':hashlib.sha256(raw).hexdigest(),
            'reported_format':'PE32+ x64 (producer claim)',
            'reported_section_count':len(sections),
            'reported_executable_section_count':sum(s[2] for s in sections),
            'reported_executable_file_bytes':sum(s[0] for s in sections if s[2]),
            'semantic_status':'unverified-producer-metadata',
            'scope':'offline read-only; no recovered source or execution'}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('inventory', type=Path)
    parser.add_argument('binary', type=Path)
    args = parser.parse_args(argv)
    try:
        result = import_inventory(args.inventory, args.binary)
    except (OSError, ValueError, RecursionError):
        parser.exit(2, 'inventory rejected: invalid, unavailable, or mismatched input\n')
    print(json.dumps(result, sort_keys=True, indent=2))


if __name__ == '__main__':
    main()
