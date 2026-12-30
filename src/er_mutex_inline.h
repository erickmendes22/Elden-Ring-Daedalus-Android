#pragma once
#include <stdint.h>
#include <string.h>
// Keep the original syscall at +8 and its continuation at +10 for fibers.
// SysV only. GS:16 is tcb_thread, set by runtime_thread.c::attach.
// Both transitions use a locked CAS, including when scalar TSO is off.
static inline void er_mutex_code(uint8_t *code, int op) {
    const uint8_t path[] = {
        0x48,0x85,0xff,                 // test rdi,rdi
        0x74,0,                        // null -> host
        0x4c,0x8b,0x07,                // r8 = *handle
        0x49,0x83,0xf8,0x02,
        0x76,0,                        // lazy or destroyed -> host
        0x65,0x4c,0x8b,0x0c,0x25,0x10,0,0,0, // r9 = gs:[16]
        0x31,0xc0,
        0x90,0x90,0x90,                // unlock exchanges r9 with rax
        0xf0,0x4d,0x0f,0xb1,0x08,      // lock cmpxchg [r8],r9
        0x75,0,                        // mismatch -> host
        0x31,0xc0,0xc3
    };
    memcpy(code+16,path,sizeof(path));
    if (op==2) {
        code[16+25]=0x49;
        code[16+26]=0x91;
    }
    code[16+4]=(uint8_t)(3-(16+5));
    code[16+13]=(uint8_t)(3-(16+14));
    code[16+34]=(uint8_t)(3-(16+35));
    code[0]=0xeb; code[1]=14;
}
