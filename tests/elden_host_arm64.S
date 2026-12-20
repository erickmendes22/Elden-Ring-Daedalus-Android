// SPDX-License-Identifier: GPL-2.0-or-later
// Link directly with the staged host_call_arm64.S. Linux AArch64, no libc.
.global _start
.bss
.balign 64
state: .skip 1024
stackArgs: .skip 96
.text
_start:
    ldr x20,=state
    ldr x21,=stackArgs
    mov x22,#0
again:
    str x21,[x20,#64]
    add x9,x22,#1
    stp x9,x22,[x20,#80]
    add x10,x22,#2
    add x11,x22,#3
    stp x11,x10,[x20,#40]
    add x12,x22,#4
    add x13,x22,#5
    stp x12,x13,[x20,#96]
    str x22,[x21,#8]
    str x11,[x21,#24]
    str x10,[x20,#448]
    mov x0,x20
    adr x1,sum
    bl bbcpu_aot_host_call
    ldr x23,[x20,#32]
    mov x8,#6
    mov x9,#15
    madd x9,x8,x22,x9
    cmp x23,x9
    b.ne fail
    // No guest argument stack is necessary for the six-word entry.
    str xzr,[x20,#64]
    str xzr,[x20,#448]
    str xzr,[x20,#464]
    add x10,x22,#2
    str x10,[x20,#48]
    mov x0,x20
    adr x1,sum
    bl bbcpu_aot_host_call_words
    ldr x8,[x20,#32]
    cmp x23,x8
    b.ne fail
    ldr x9,[x20,#48]
    cmp x9,#77
    b.ne fail
    ldr x9,[x20,#448]
    cmp x9,#71
    b.ne fail
    ldr x9,[x20,#464]
    cmp x9,#72
    b.ne fail
    add x10,x22,#2
    str x10,[x20,#448]
    str x21,[x20,#64]
    mov x0,x20
    adr x1,full
    bl bbcpu_aot_host_call
    ldr x8,[x20,#32]
    add x9,x22,x22,lsl #1
    add x9,x9,#5
    cmp x8,x9
    b.ne fail
    add x22,x22,#1
    cmp x22,#256,lsl #12
    b.ne again
    mov x0,#0
    b exit
sum:
    cmp x0,x22
    b.ne fail
    sub x8,x1,x0
    cmp x8,#1
    b.ne fail
    sub x8,x2,x0
    cmp x8,#2
    b.ne fail
    sub x8,x3,x0
    cmp x8,#3
    b.ne fail
    sub x8,x4,x0
    cmp x8,#4
    b.ne fail
    sub x8,x5,x0
    cmp x8,#5
    b.ne fail
    add x0,x0,x1
    add x0,x0,x2
    add x0,x0,x3
    add x0,x0,x4
    add x0,x0,x5
    mov x1,#77
    mov x9,#71
    fmov d0,x9
    mov x9,#72
    fmov d1,x9
    ret
full:
    ldr x9,[sp]
    fmov x10,d0
    add x0,x6,x9
    add x0,x0,x10
    ret
fail:
    mov x0,#1
exit:
    mov x8,#93
    svc #0
