"""SkellLang binary inventory, ported from the existing SkellDecompiler PE reader.

Read-only format identification and header metadata. No target execution,
source recovery, protection bypass, key recovery, or external services.
"""
import argparse
import hashlib
import json
import stat
import struct
from dataclasses import dataclass
from pathlib import Path

MAX_BYTES = 64 * 1024 * 1024

def read_snapshot(path):
    path = Path(path)
    if path.is_symlink():
        raise ValueError("symlink input refused")
    info = path.stat()
    if not stat.S_ISREG(info.st_mode) or not 0 < info.st_size <= MAX_BYTES:
        raise ValueError("invalid input file or size")
    with path.open("rb") as f:
        data = f.read(MAX_BYTES + 1)
    if not 0 < len(data) <= MAX_BYTES or len(data) != info.st_size:
        raise ValueError("input changed size or exceeds limit")
    return data

@dataclass(frozen=True)
class Section:
    name: str
    rva: int
    virtual_size: int
    file_offset: int
    file_size: int
    characteristics: int

    @property
    def executable(self):
        return bool(self.characteristics & 0x20000000)


class PEFormatError(ValueError):
    pass


class PE:
    def __init__(self, path):
        self.path = Path(path)
        # Restrict input to the supplied PE file. Never execute or patch it.
        self._parse(read_snapshot(self.path))

    @classmethod
    def from_snapshot(cls, data, name="snapshot"):
        if not isinstance(data, bytes) or not 0 < len(data) <= MAX_BYTES:
            raise PEFormatError("Invalid snapshot size or type")
        instance = cls.__new__(cls)
        instance.path = Path(name)
        instance._parse(data)
        return instance

    def _parse(self, data):
        self.data = data
        b = self.data
        if len(b) < 0x100 or b[:2] != b"MZ":
            raise PEFormatError("Missing DOS PE header")
        pe_offset = self._unpack("<I", 0x3C)[0]
        if pe_offset < 0x40 or pe_offset > len(b) - 0x100 or b[pe_offset:pe_offset+4] != b"PE\0\0":
            raise PEFormatError("Missing or out-of-range PE signature")
        coff = pe_offset + 4
        machine, section_count = self._unpack("<HH", coff)
        optional_size = self._unpack("<H", coff+16)[0]
        optional_offset = coff + 20
        if machine != 0x8664 or self._unpack("<H", optional_offset)[0] != 0x20B:
            raise PEFormatError("Requires an x64 PE32+ image")
        if section_count < 1 or section_count > 96 or optional_size < 0x70:
            raise PEFormatError("Unexpected section count or optional header")
        self.image_base = self._unpack("<Q", optional_offset+24)[0]
        directory_count = self._unpack("<I",optional_offset+108)[0]
        self.import_directory_rva, self.import_directory_size = self._unpack("<II",optional_offset+120) if optional_size>=128 and directory_count>=2 else (0,0)
        self.exception_directory = self._unpack("<II",optional_offset+136) if optional_size>=144 and directory_count>=4 else (0,0)
        section_start = optional_offset + optional_size
        if section_start + section_count*40 > len(b):
            raise PEFormatError("Truncated section table")
        self.sections = []
        for i in range(section_count):
            o = section_start+i*40
            name, size, rva, nbytes, pos, _, _, _, _, flags = self._unpack("<8sIIIIIIHHI", o)
            if nbytes and (pos > len(b) or nbytes > len(b)-pos):
                raise PEFormatError("Truncated or overflowing section contents")
            self.sections.append(Section(name.rstrip(b"\x00").decode("ascii","replace"),rva,size,pos,nbytes,flags))
        self.sha256 = hashlib.sha256(b).hexdigest()

    def _unpack(self, fmt, offset):
        n = struct.calcsize(fmt)
        if offset < 0 or offset+n > len(self.data):
            raise PEFormatError("Out-of-bounds PE read")
        return struct.unpack_from(fmt, self.data, offset)

    def inventory(self):
        return {
            "name":self.path.name, "bytes":len(self.data), "sha256":self.sha256,
            "image_base":hex(self.image_base),
            "sections":[{"name":s.name,"rva":hex(s.rva),"file_size":s.file_size,
                         "virtual_size":s.virtual_size,"executable":s.executable} for s in self.sections]
        }

def classify(data):
    """Magic/header recognition, NOT structural validation or decompilation."""
    if data.startswith(b"MZ"):
        if len(data) < 64:
            return "invalid-PE-header"
        off = int.from_bytes(data[60:64], "little")
        if off < 64 or off > len(data)-26 or data[off:off+4] != b"PE\0\0":
            return "invalid-PE-header"
        machine = int.from_bytes(data[off+4:off+6], "little")
        magic = int.from_bytes(data[off+24:off+26], "little")
        if machine == 0x8664 and magic == 0x20b:
            return "PE32+-x64"
        return "PE-other"
    if data.startswith(b"\x7fELF"):
        return "ELF" if len(data) >= 16 and data[4] in (1,2) and data[5] in (1,2) and data[6] == 1 else "invalid-ELF-header"
    if data[:4] in (b"\xfe\xed\xfa\xce",b"\xce\xfa\xed\xfe",b"\xfe\xed\xfa\xcf",b"\xcf\xfa\xed\xfe"):
        return "Mach-O-thin-candidate"
    if data[:4] == b"\xca\xfe\xba\xbe":
        return "Java-class-or-Mach-O-fat-candidate"
    if data[:4] == b"\0asm":
        return "Wasm-v1-candidate" if data[4:8] == b"\x01\0\0\0" else "Wasm-unsupported-version"
    if data[:4] == b"dex\n":
        return "DEX-candidate"
    if data[:4] in (b"PK\x03\x04",b"PK\x05\x06",b"PK\x07\x08"):
        return "ZIP-container-candidate"
    return "unknown"

def identify(path):
    data = read_snapshot(path)
    kind = classify(data)
    return {"schema":"skell.binary-identity.v1","format":kind,
            "bytes":len(data),"sha256":hashlib.sha256(data).hexdigest(),
            "status":"header-identification-only"}

def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=Path)
    parser.add_argument("--pe-inventory", action="store_true",
                        help="existing bounded PE32+ x64 section inventory")
    args = parser.parse_args(argv)
    try:
        result = PE(args.path).inventory() if args.pe_inventory else identify(args.path)
    except (ValueError, OSError, struct.error):
        parser.exit(2, "input rejected: malformed or unavailable\n")
    print(json.dumps(result, sort_keys=True, indent=2))

if __name__ == "__main__":
    main()
