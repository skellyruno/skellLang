"""Read-only, bounded analysis evidence for owned or authorized inputs.

Header metadata and report reconciliation only; never executes a target.
"""
import hashlib
import json
import struct
from pathlib import Path

from .decompiler_inventory import PE, classify, read_snapshot

SCHEMA = 'skell.analysis-evidence.v1'
MAX_EVIDENCE = 256 * 1024


def canonical(value):
    return json.dumps(value, sort_keys=True, separators=(',', ':'), allow_nan=False).encode('ascii')


def elf_header(data):
    if len(data) < 16 or classify(data) != 'ELF':
        raise ValueError('invalid ELF identification')
    bits = 32 if data[4] == 1 else 64
    endian = '<' if data[5] == 1 else '>'
    fmt = endian + ('HHIIIIIHHHHHH' if bits == 32 else 'HHIQQQIHHHHHH')
    minimum = 16 + struct.calcsize(fmt)
    if len(data) < minimum:
        raise ValueError('truncated ELF header')
    kind, machine, version, _, phoff, shoff, _, ehsize, phentsize, phnum, shentsize, shnum, shstr = struct.unpack_from(fmt, data, 16)
    if version != 1 or ehsize != minimum:
        raise ValueError('invalid ELF header size or version')
    if phnum == 65535 or shstr == 65535 or (shoff and not shnum):
        raise ValueError('extended ELF numbering unsupported')
    for offset, width, count, expected in ((phoff, phentsize, phnum, 32 if bits == 32 else 56), (shoff, shentsize, shnum, 40 if bits == 32 else 64)):
        if count and (width != expected or offset < minimum or offset > len(data) or count > (len(data)-offset)//width):
            raise ValueError('invalid ELF table range')
    if (not shnum and shstr) or (shnum and shstr >= shnum):
        raise ValueError('invalid ELF section-name index')
    return {'format':'ELF','bits':bits,'byte_order':'little' if endian == '<' else 'big',
            'machine':machine,'object_type':kind,'program_header_count':phnum,'section_header_count':shnum}


def inspect(path):
    data = read_snapshot(path)
    kind = classify(data)
    if kind == 'PE32+-x64':
        pe = PE.from_snapshot(data, Path(path).name)
        meta = {'format':kind, 'section_count':len(pe.sections),
                'executable_section_count':sum(s.executable for s in pe.sections),
                'executable_file_bytes':sum(s.file_size for s in pe.sections if s.executable)}
        status = 'bounded-section-inventory'
        digest = pe.sha256
    elif kind == 'ELF':
        digest = hashlib.sha256(data).hexdigest()
        meta = elf_header(data)
        status = 'bounded-header-inventory'
    else:
        digest = hashlib.sha256(data).hexdigest()
        meta = {'format':kind}
        status = 'candidate-only'
    return {'schema':SCHEMA, 'sha256':digest, 'bytes':len(data),
            'status':status, 'metadata':meta}


def reconcile_pe(local, imported):
    """Compare R1 summary to a fresh R3 observation. No confidence promotion."""
    if local.get('schema') != SCHEMA or local.get('status') != 'bounded-section-inventory':
        raise ValueError('PE observation required')
    if imported.get('schema') != 'skell.inventory-summary.v1' or imported.get('identity') != 'sha256-and-size-match':
        raise ValueError('validated R1 summary required')
    if (local['sha256'], local['bytes']) != (imported.get('sha256'), imported.get('bytes')):
        raise ValueError('input identity mismatch')
    fields = ('section_count','executable_section_count','executable_file_bytes')
    differences = [field for field in fields if type(imported.get('reported_'+field)) is not int or local['metadata'][field] != imported['reported_'+field]]
    return {'schema':'skell.analysis-comparison.v1','sha256':local['sha256'],
            'compared_fields':list(fields),'differences':differences,
            'status':'metadata-disagreement' if differences else 'metadata-agreement-only'}


def archive_observation(directory, observation):
    """Create-only evidence archive. Never treat stored bytes as trusted analysis."""
    raw = canonical(observation)
    if len(raw) > MAX_EVIDENCE:
        raise ValueError('evidence exceeds limit')
    directory = Path(directory)
    directory.mkdir(parents=True, exist_ok=True)
    path = directory / (hashlib.sha256(raw).hexdigest() + '.json')
    try:
        with path.open('xb') as stream:
            stream.write(raw)
    except FileExistsError:
        if path.is_symlink() or not path.is_file():
            raise ValueError('unsafe archive entry')
        with path.open('rb') as stream:
            if stream.read(MAX_EVIDENCE + 1) != raw:
                raise ValueError('archive entry does not match fresh evidence')
    return path


def main(argv=None):
    import argparse
    from .decompiler_bridge import import_inventory
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('--report', type=Path, help='optional original PE inventory JSON')
    parser.add_argument('--archive', type=Path, help='trusted local evidence directory')
    args = parser.parse_args(argv)
    try:
        result = inspect(args.binary)
        if args.report:
            result = {'observation':result, 'comparison':reconcile_pe(result, import_inventory(args.report, args.binary))}
        if args.archive:
            archive_observation(args.archive, result)
    except (OSError, ValueError, RecursionError, struct.error):
        parser.exit(2, 'analysis rejected: invalid, unavailable or inconsistent input\n')
    print(json.dumps(result, sort_keys=True, indent=2))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
