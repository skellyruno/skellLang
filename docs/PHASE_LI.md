# Phase LI — standalone native flow runner

Phase L exact-head CI 49750342128 passed 10/10. Build skell-flow with the native
frontend CMake project, or compile native/cli/flow_main.cpp as C++17.
Usage: skell-flow verify source.flow x y (unsigned decimal 64-bit inputs).
Modes run, interpret, verify. Run and verify use validated generated x64 code,
allocate RW then RX, and release the mapping via RAII. No arbitrary binary
loading, calls, system calls or memory operands in the research grammar.
Source capped at 16384 bytes, 256 instructions, forward branches.
Local GCC and Clang ASan/UBSan each passed 256 external-process checks with
independent Python formulas; function-type sanitizer excluded at generated
entry. Full Windows/Linux CI pending. This runner is not the full production
SkellLang compiler or self-hosting.
