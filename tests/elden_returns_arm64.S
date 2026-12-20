// SPDX-License-Identifier: GPL-2.0-or-later
// Compare direct returns for the reference and the SysV register path.
// Exercise a nonlocal exit after every possible call in the chain.
.global _start, bbr_unwound, target
.bss
.balign 64
a: .skip 192
b: .skip 192
.text
_start:
    ldr x19,=a
    ldr x20,=b
    mov x21,#0
loop:
    mov x8,#0
reset:
    add x9,x21,x8
    str x9,[x19,x8]
    str x9,[x20,x8]
    add x8,x8,#8
    cmp x8,#192
    b.ne reset
    and x22,x21,#31
    str x22,[x19]
    str x22,[x20]
    stp xzr,xzr,[x19,#8]
    stp xzr,xzr,[x20,#8]
    mov x0,x19
    bl baseline
    mov x0,x20
    bl candidate
    mov x8,#0
check:
    ldr x9,[x19,x8]
    ldr x10,[x20,x8]
    cmp x9,x10
    b.ne fail
    add x8,x8,#8
    cmp x8,#192
    b.ne check
    add x21,x21,#1
    cmp x21,#256,lsl #12
    b.ne loop
    mov x0,#0
    b exit
target:
    mov x8,#33
    ldp x9,x10,[x0]
    cmp x9,x10
    b.ne normal
    mov x8,#34
    str xzr,[x0,#56]
normal:
    add x10,x10,#1
    str x10,[x0,#8]
    str x8,[x0,#24]
    ret
bbr_unwound:
    mov x10,#1
    str x10,[x0,#16]
    ret
fail:
    mov x0,#1
exit:
    mov x8,#93
    svc #0
