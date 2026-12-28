// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Program start for a QNX 6.5 armle-v7 program, for a toolchain installed without its ARM target files (no crt1.o).
// Same steps as the crt1.o inside BMW's programs: _init_libc(argc, argv, envp, auxv, exit function), main, exit.
// No constructors are run: plain C only.
__asm__(
    ".text\n.arm\n.global _start\n.type _start, %function\n_start:\n"
    "  mov   r7, r0\n"                  // the loader's exit function
    "  ldr   r4, [sp]\n"
    "  add   r5, sp, #4\n"
    "  add   r6, r5, r4, lsl #2\n"
    "  add   r6, r6, #4\n"
    "  mov   r3, r6\n"
    "1: ldr  ip, [r3], #4\n"
    "  teq   ip, #0\n"
    "  bne   1b\n"
    "  bic   sp, sp, #7\n"
    "  sub   sp, sp, #8\n"
    "  str   r7, [sp]\n"
    "  mov   r0, r4\n  mov   r1, r5\n  mov   r2, r6\n"
    "  bl    _init_libc\n"
    "  mov   r0, r4\n  mov   r1, r5\n  mov   r2, r6\n"
    "  bl    main\n"
    "  bl    exit\n"
    "2: b    2b\n");
