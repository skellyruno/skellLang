# Phase LIII — SKX v1 restricted executable image

LII passed all ten CI jobs. New opt-in skell-skx emits a real binary file
from the existing restricted flow grammar. The 32-byte little-endian header
contains eight u32 words: magic SKX/NUL, version 1, architecture 3 (i386),
ABI 1 (EAX return via int 0x80), code length, entry offset zero, expected
diagnostic return, FNV-1a payload checksum. Code begins immediately at 32.
The validator accepts only the existing two-immediate prologue, arithmetic
and forward branches to validated instruction boundaries, and fixed exit.
One code page and at most 256 operations. No relocations, imports, filesystem,
general loader or full .skell lowering. FNV is corruption detection only;
expected value is unauthenticated diagnostic metadata. Do not treat as signed.
Output file check is not atomic against concurrent writers. Use new paths.

Local GCC and Clang ASan/UBSan each passed 512 valid images and 68096
rejections (truncation, single-bit mutation except expected return,
recomputed-checksum illegal opcode and invalid branch targets).
Sample SIGNAL 71-byte image generated from existing source, input 7 and 3.
Full CI and independent SkellOS runtime execution pending.
No main changes or milestone credit claimed.
