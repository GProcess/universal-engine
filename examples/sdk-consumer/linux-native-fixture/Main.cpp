// Linux x86-64 syscall ABI. Independently compiled controlled subjects.
// No C++ runtime, dynamic loader, allocator, or unrestricted helper code.
#if defined(UE_LINUX_WAIT_FIXTURE)
__asm__(R"(
.text
.global _start
.type _start,@function
_start:
    lea .Ldelay(%rip), %rdi
    xor %esi, %esi
    mov $35, %eax
    syscall
    test %rax, %rax
    jne .Lfail
    mov $99, %edi
    jmp .Lexit
.Lfail:
    mov $60, %edi
.Lexit:
    mov $231, %eax
    syscall
.section .rodata
.balign 8
.Ldelay:
    .quad 2, 0
)");
#elif defined(UE_LINUX_CPU_FIXTURE)
__asm__(R"(
.text
.global _start
.type _start,@function
_start:
    jmp _start
)");
#elif defined(UE_LINUX_MEMORY_FIXTURE)
__asm__(R"(
.text
.global _start
.type _start,@function
_start:
    lea .Lmemory(%rip), %rax
    movb $1, 100663295(%rax)
    mov $77, %edi
    mov $231, %eax
    syscall
.bss
.balign 4096
.Lmemory:
    .skip 100663296
)");
#else
__asm__(R"(
.text
.global _start
.type _start,@function
_start:
    cmpq $1, (%rsp)
    jne .Lfail
    cmpq $0, 16(%rsp)
    jne .Lfail
    cmpq $0, 24(%rsp)
    jne .Lfail

    # No inherited standard, image, control or high sentinel descriptor.
    xor %edi, %edi
.Lclose:
    mov $3, %eax
    syscall
    cmp $-9, %rax
    jne .Lfail
    inc %edi
    cmp $5, %edi
    jne .Lclose
    mov $200, %edi
    mov $3, %eax
    syscall
    cmp $-9, %rax
    jne .Lfail

    # No filesystem open or network socket, including harmless controls.
    mov $-100, %edi
    lea .Lnull(%rip), %rsi
    xor %edx, %edx
    xor %r10d, %r10d
    mov $257, %eax
    syscall
    cmp $-1, %rax
    jne .Lfail
    mov $1, %edi
    mov $1, %esi
    xor %edx, %edx
    mov $41, %eax
    syscall
    cmp $-1, %rax
    jne .Lfail

    # A valid fork must be denied. If a defective filter creates a
    # controlled child, both paths immediately exit with failure.
    mov $57, %eax
    syscall
    cmp $-1, %rax
    jne .Lfail

    # No second executable transition. A nonexistent pathname is never
    # used to execute a host program, even in a failing test.
    lea .Lmissing(%rip), %rdi
    xor %esi, %esi
    xor %edx, %edx
    mov $59, %eax
    syscall
    cmp $-1, %rax
    jne .Lfail
    mov $3, %edi
    lea .Lmissing(%rip), %rsi
    xor %edx, %edx
    xor %r10d, %r10d
    mov $4096, %r8d
    mov $322, %eax
    syscall
    cmp $-38, %rax
    jne .Lfail
    mov $3, %edi
    lea .Lempty(%rip), %rsi
    xor %edx, %edx
    xor %r10d, %r10d
    mov $4096, %r8d
    mov $322, %eax
    syscall
    cmp $-38, %rax
    jne .Lfail
    mov $42, %edi
    jmp .Lexit
.Lfail:
    mov $61, %edi
.Lexit:
    mov $231, %eax
    syscall
.section .rodata
.Lnull:
    .asciz "/dev/null"
.Lmissing:
    .asciz "/ue-native-test-nonexistent"
.Lempty:
    .asciz ""
)");
#endif
