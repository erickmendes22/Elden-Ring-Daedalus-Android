# x86-64 pool pop for the 1.00 and 1.17 allocator. Enter after the list selection.
# r15 = pool, rax = active slab footer. Exit via original epilogue.
.intel_syntax noprefix
.text
mov r14,[rax+16]
mov rcx,rax
sub rcx,r14
jbe bad
test cl,7
jnz bad
cmp rcx,[r15+64]
ja bad
mov rcx,[r14]
mov [rax+16],rcx
dec qword ptr [rax+24]
test rcx,rcx
jnz done
full:
mov [r15],rcx
lea rdx,[r15+32]
mov rdi,[rdx]
mov [rdx],rax
mov [rdi+8],rax
mov [rax],rdi
mov [rax+8],rdx
test r14,r14
jnz done
jmp start-0x1e
bad:
# Quarantine the damaged free chain. Preserve all live allocations and
# use the normal full-list path so subsequent frees are still accepted.
xor ecx,ecx
mov [rax+16],rcx
mov [rax+24],rcx
xor r14d,r14d
jmp full
fresh:
mov rdi,[r15+88]
xor edx,edx
sub rdx,[r15+72]
mov r12,[r15+64]
xor r14d,r14d
mov rax,[rdi]
lea rsi,[r12+32]
call [rax+88]
test rax,rax
jz done
mov r14,rax
lea r8,[rax+r12]
mov [r15],r8
mov rcx,[r15+80]
dec rcx
mov [r8+24],rcx
inc qword ptr [r15+8]
mov rdx,[r15+48]
mov rsi,r8
xor edi,edi
chain:
sub rsi,rdx
mov [rsi],rdi
mov rdi,rsi
dec rcx
jnz chain
mov [r8+16],rsi
.org 0xb7,0x90
done:
.set start, .-0xb7
