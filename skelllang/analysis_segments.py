"""Bounded ELF program-segment inventory, including sectionless executables.
Read-only metadata; does not load, execute, or modify a target.
"""
import hashlib
import json
import struct
from pathlib import Path
from .analysis_evidence import elf_header
from .decompiler_inventory import read_snapshot

MAX_PROGRAM_HEADERS = 1024


def segment_inventory(data):
    header = elf_header(data)
    wide = header['bits'] == 64
    order = '<' if header['byte_order'] == 'little' else '>'
    count = header['program_header_count']
    if count > MAX_PROGRAM_HEADERS:
        raise ValueError('program header count exceeds analysis budget')
    entry, offset = struct.unpack_from(order + ('QQ' if wide else 'II'), data, 24)
    width = 56 if wide else 32
    segments = []
    for index in range(count):
        pos = offset + index * width
        if wide:
            kind, flags, fileoff, va, _, fs, ms, align = struct.unpack_from(order+'IIQQQQQQ', data, pos)
        else:
            kind, fileoff, va, _, fs, ms, flags, align = struct.unpack_from(order+'IIIIIIII', data, pos)
        if fs and (fileoff > len(data) or fs > len(data)-fileoff):
            raise ValueError('program segment exceeds file bounds')
        if kind != 1:
            continue
        limit = 1 << header['bits']
        if fs > ms or va + ms > limit:
            raise ValueError('invalid load segment extent')
        if align > 1 and (align & (align-1) or va % align != fileoff % align):
            raise ValueError('invalid load segment alignment')
        segments.append({'file_bytes':fs,'memory_bytes':ms,'read':bool(flags&4),
                         'write':bool(flags&2),'execute':bool(flags&1),
                         'entry_in_file_backed_range':bool(flags&1 and va <= entry < va+fs)})
    return {'schema':'skell.elf-segments.v1','sha256':hashlib.sha256(data).hexdigest(),
            'bytes':len(data),'header':header,'load_segments':segments,
            'entry_in_executable_file_range':any(s['entry_in_file_backed_range'] for s in segments),
            'status':'program-segment-metadata-only'}


def main():
    import argparse
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('binary',type=Path)
    a = p.parse_args()
    try:
        report = segment_inventory(read_snapshot(a.binary))
    except (OSError, ValueError, struct.error):
        p.exit(2, 'invalid or unavailable ELF input\n')
    print(json.dumps(report,sort_keys=True,indent=2))

if __name__ == '__main__':
    main()
