/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026, jianglijia
 */
// ACRC system-service stub, compiled as its own translation unit so the
// compiler cannot inline it or infer a return value from the arguments.
// The C ABI delivers the eight arguments in a0..a7 (which is exactly the
// kernel ACRC convention: args a0..a5, number a7); the kernel writes the
// result to a0 and the stub returns it.
long linx_sc8(long a0, long a1, long a2, long a3, long a4, long a5,
              long a6, long a7)
{
    register long r0 __asm__("a0") = a0;
    register long r1 __asm__("a1") = a1;
    register long r2 __asm__("a2") = a2;
    register long r3 __asm__("a3") = a3;
    register long r4 __asm__("a4") = a4;
    register long r5 __asm__("a5") = a5;
    register long r6 __asm__("a6") = a6;
    register long r7 __asm__("a7") = a7;
    __asm__ volatile(".4byte 0x0010302b\n\t.2byte 0x0000"
                     : "+r"(r0)
                     : "r"(r1), "r"(r2), "r"(r3), "r"(r4),
                       "r"(r5), "r"(r6), "r"(r7)
                     : "memory");
    return r0;
}
