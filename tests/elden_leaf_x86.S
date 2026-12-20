# Synthetic direct calls. Assemble with as --64 and link with
# ld --eh-frame-hdr -e start -Ttext=0x1000.
.intel_syntax noprefix
.text
.macro fun name
.balign 256
.global \name
.type \name,@function
\name:
.cfi_startproc
.endm
.macro end name
.cfi_endproc
.size \name,.-\name
.endm
fun start
call u32
ret
end start
fun u32
mov eax,[rdi-7]
ret
end u32
fun wide
call u64
ret
end wide
fun u64
mov rax,[rdi+127]
ret
end u64
fun almost
call different
ret
end almost
fun different
mov eax,[rdi-7]
not eax
ret
end different
fun inc
call ref
ret
end inc
fun ref
mov eax,1
lock xadd [rdi],eax
ret
end ref
fun decRef
call unref
ret
end decRef
fun unref
mov eax,-1
lock xadd [rdi],eax
ret
end unref
