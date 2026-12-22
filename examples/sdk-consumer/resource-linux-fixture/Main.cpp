// Independent raw static subject. Wire bytes are encoded independently of UE.
__asm__(R"(
.text
.global _start
.type _start,@function
_start:
    cld
    cmpq $1, (%rsp)
    jne .Lfail
    cmpq $0, 16(%rsp)
    jne .Lfail
    cmpq $0, 24(%rsp)
    jne .Lfail
    # The channel cannot be duplicated or used to pass descriptors.
    mov $5, %edi
    mov $32, %eax
    syscall
    cmp $-1, %rax
    jne .Lfail
    mov $5, %edi
    xor %esi, %esi
    xor %edx, %edx
    mov $46, %eax
    syscall
    cmp $-1, %rax
    jne .Lfail
    mov $-100, %edi
    lea .Lnull(%rip), %rsi
    xor %edx, %edx
    xor %r10d, %r10d
    mov $257, %eax
    syscall
    cmp $-1, %rax
    jne .Lfail
    mov $4, %edi
    lea .Lbuffer(%rip), %rsi
    mov $1, %edx
    xor %eax, %eax
    syscall
    cmp $-1, %rax
    jne .Lfail
    mov $1, %edi
    lea .Lbuffer(%rip), %rsi
    mov $1, %edx
    mov $1, %eax
    syscall
    cmp $-1, %rax
    jne .Lfail
    xor %edi, %edi
    mov $3, %eax
    syscall
    cmp $-9, %rax
    jne .Lfail
)");
#if defined(UE_RESOURCE_STALL_FIXTURE)
__asm__(R"(
.Lstall:
    call .Ldelay
    jmp .Lstall
)");
#else
__asm__(R"(
    lea .Lrequest1(%rip), %r12
    mov $(.Lrequest1_end-.Lrequest1), %r13d
    mov $1, %r14d
    call .Ltransfer
    lea .Lbuffer(%rip), %r12
    mov $(.Lreply1_end-.Lreply1), %r13d
    xor %r14d, %r14d
    call .Ltransfer
    lea .Lbuffer(%rip), %rsi
    lea .Lreply1(%rip), %rdi
    mov $(.Lreply1_end-.Lreply1), %ecx
    repe cmpsb
    jne .Lfail
)");
#if defined(UE_RESOURCE_REPLAY_FIXTURE)
__asm__(R"(
    lea .Lrequest1(%rip), %r12
    mov $(.Lrequest1_end-.Lrequest1), %r13d
    mov $1, %r14d
    call .Ltransfer
.Lreplay_wait:
    call .Ldelay
    jmp .Lreplay_wait
)");
#else
__asm__(R"(
    lea .Lrequest2(%rip), %r12
    mov $(.Lrequest2_end-.Lrequest2), %r13d
    mov $1, %r14d
    call .Ltransfer
    lea .Lbuffer(%rip), %r12
    mov $(.Lreply2_end-.Lreply2), %r13d
    xor %r14d, %r14d
    call .Ltransfer
    lea .Lbuffer(%rip), %rsi
    lea .Lreply2(%rip), %rdi
    mov $(.Lreply2_end-.Lreply2), %ecx
    repe cmpsb
    jne .Lfail
    mov $42, %edi
    jmp .Lexit
)");
#endif
#endif
__asm__(R"(
.Ltransfer:
    mov $5, %edi
    mov %r12, %rsi
    mov %r13, %rdx
    mov %r14d, %eax
    syscall
    cmp $-11, %rax
    je .Lagain
    cmp $-4, %rax
    je .Ltransfer
    test %rax, %rax
    jle .Lfail
    add %rax, %r12
    sub %rax, %r13
    jne .Ltransfer
    ret
.Lagain:
    call .Ldelay
    jmp .Ltransfer
.Ldelay:
    lea .Lpause(%rip), %rdi
    xor %esi, %esi
    mov $35, %eax
    syscall
    ret
.Lfail:
    mov $62, %edi
.Lexit:
    mov $231, %eax
    syscall
.section .rodata
.balign 8
.Lpause:
    .quad 0, 1000000
.Lnull:
    .asciz "/dev/null"
.Lrequest1:
    .byte 85,69,66,70,0,1,0,0,0,0,0,97,0,24,0,17
    .byte 0,0,0,1,0,0,0,0,0,0,0,0,0,0,0,1
    .byte 0,0,0,0,0,0,0,0,117,101,46,114,101,115,111,117
    .byte 114,99,101,46,114,101,97,100,95,114,101,113,117,101,115,116
    .byte 117,101,46,98,111,117,110,100,97,114,121,46,98,121,116,101
    .byte 115,0,0,0,0,0,0,0,17,0,0,0,0,0,0,0
    .byte 29,0,0,0,0,0,0,0,1,0,0,0,4
.Lrequest1_end:
.Lrequest2:
    .byte 85,69,66,70,0,1,0,0,0,0,0,97,0,24,0,17
    .byte 0,0,0,1,0,0,0,0,0,0,0,0,0,0,0,1
    .byte 0,0,0,0,0,0,0,0,117,101,46,114,101,115,111,117
    .byte 114,99,101,46,114,101,97,100,95,114,101,113,117,101,115,116
    .byte 117,101,46,98,111,117,110,100,97,114,121,46,98,121,116,101
    .byte 115,0,0,0,0,0,0,0,17,0,0,0,0,0,0,0
    .byte 29,0,0,0,0,0,0,0,2,0,0,0,2
.Lrequest2_end:
.Lreply1:
    .byte 85,69,66,70,0,1,0,0,0,0,0,95,0,22,0,17
    .byte 0,0,0,1,0,0,0,0,0,0,0,0,0,0,0,1
    .byte 0,0,0,0,0,0,0,0,117,101,46,114,101,115,111,117
    .byte 114,99,101,46,114,101,97,100,95,114,101,112,108,121,117,101
    .byte 46,98,111,117,110,100,97,114,121,46,98,121,116,101,115,0
    .byte 0,0,0,0,0,0,17,0,0,0,0,0,0,0,29,0
    .byte 0,0,0,0,0,0,1,85,110,105,118
.Lreply1_end:
.Lreply2:
    .byte 85,69,66,70,0,1,0,0,0,0,0,93,0,22,0,17
    .byte 0,0,0,1,0,0,0,0,0,0,0,0,0,0,0,1
    .byte 0,0,0,0,0,0,0,0,117,101,46,114,101,115,111,117
    .byte 114,99,101,46,114,101,97,100,95,114,101,112,108,121,117,101
    .byte 46,98,111,117,110,100,97,114,121,46,98,121,116,101,115,0
    .byte 0,0,0,0,0,0,17,0,0,0,0,0,0,0,29,0
    .byte 0,0,0,0,0,0,2,101,114
.Lreply2_end:
.bss
.balign 16
.Lbuffer:
    .skip 256
)");
