// Transitions between 64-bit host code and 32-bit guest code. See internal.h for the Thread layout.
#define HOST_RSP 0
#define HOST_FS 8
#define TEB 16
#define HOST_CW 24
#define GUEST_CW 26
#define SELECTOR 28
#define BASE_RSP 32
#define TEB_THREAD 0xf70
#define GUEST_CS 0x23

// struct CpuState of guest.h: xmm0 to xmm7, then Regs. At a call out of the guest it lies directly below HOST_RSP.
#define FRAME_BYTES 176
#define R_EAX 128
#define R_ECX 132
#define R_EDX 136
#define R_EBX 140
#define R_ESI 144
#define R_EDI 148
#define R_EBP 152
#define R_ESP 156
#define R_EFLAGS 160
#define R_EIP 164

.macro SAVE_XMM frame
    movaps %xmm0, (\frame)
    movaps %xmm1, 16(\frame)
    movaps %xmm2, 32(\frame)
    movaps %xmm3, 48(\frame)
    movaps %xmm4, 64(\frame)
    movaps %xmm5, 80(\frame)
    movaps %xmm6, 96(\frame)
    movaps %xmm7, 112(\frame)
.endm
.macro LOAD_XMM frame
    movaps (\frame), %xmm0
    movaps 16(\frame), %xmm1
    movaps 32(\frame), %xmm2
    movaps 48(\frame), %xmm3
    movaps 64(\frame), %xmm4
    movaps 80(\frame), %xmm5
    movaps 96(\frame), %xmm6
    movaps 112(\frame), %xmm7
.endm

    .bss
    .globl xmn_has_fsgsbase
    .hidden xmn_has_fsgsbase
xmn_has_fsgsbase: .long 0

    .text

// Guest FS base from the Thread in \t. Clobbers rax.
.macro LOAD_GUEST_FS t
    cmpl $0, xmn_has_fsgsbase(%rip)
    je 1f
    mov TEB(\t), %rax
    wrfsbase %rax
    jmp 2f
1:  mov SELECTOR(\t), %eax
    mov %eax, %fs
2:
.endm

// Host FS base from the Thread in \t. Clobbers rax, rcx, rdi, rsi, r11 on the slow path; \t must not be one of them.
.macro LOAD_HOST_FS t
    cmpl $0, xmn_has_fsgsbase(%rip)
    je 1f
    mov HOST_FS(\t), %rax
    wrfsbase %rax
    jmp 2f
1:  mov $158, %eax            // arch_prctl
    mov $0x1002, %edi         // ARCH_SET_FS
    mov HOST_FS(\t), %rsi
    syscall
2:
.endm

// Loads the guest registers from the CpuState in rsi, with r8d = guest esp after the jump, and far-returns to eip.
.macro JUMP_GUEST
    LOAD_XMM %rsi
    sub $8, %r8
    mov R_EIP(%rsi), %eax
    mov %eax, (%r8)
    movl $GUEST_CS, 4(%r8)
    mov R_EAX(%rsi), %eax
    mov R_ECX(%rsi), %ecx
    mov R_EDX(%rsi), %edx
    mov R_EBX(%rsi), %ebx
    mov R_EDI(%rsi), %edi
    mov R_EBP(%rsi), %ebp
    mov R_ESI(%rsi), %esi
    mov %r8, %rsp
    lretl
.endm

    .globl xmn_enter
    .hidden xmn_enter
    .type xmn_enter, @function
xmn_enter:
    push %rbp
    push %rbx
    push %r12
    push %r13
    push %r14
    push %r15
    push HOST_RSP(%rdi)
    push %rsi
    sub $8, %rsp              // keep host_rsp 16-byte aligned
    mov %rsp, HOST_RSP(%rdi)
    fldcw GUEST_CW(%rdi)
    mov $0x2b, %eax
    mov %eax, %ds
    mov %eax, %es
    LOAD_GUEST_FS %rdi
    mov R_ESP(%rsi), %r8d
    JUMP_GUEST
    .size xmn_enter, .-xmn_enter

    .globl xmn_leave_entry
    .hidden xmn_leave_entry
    .type xmn_leave_entry, @function
xmn_leave_entry:              // 64-bit mode, guest registers live
    mov %esp, %r9d
    mov %fs:TEB_THREAD, %r12
    mov HOST_RSP(%r12), %rsp
    mov 8(%rsp), %r10         // CpuState*
    SAVE_XMM %r10
    mov %eax, R_EAX(%r10)
    mov %ecx, R_ECX(%r10)
    mov %edx, R_EDX(%r10)
    mov %ebx, R_EBX(%r10)
    mov %esi, R_ESI(%r10)
    mov %edi, R_EDI(%r10)
    mov %ebp, R_EBP(%r10)
    mov %r9d, R_ESP(%r10)
.Lunwind:
    cld
    fnstcw GUEST_CW(%r12)
    fldcw HOST_CW(%r12)
    LOAD_HOST_FS %r12
    add $16, %rsp
    pop HOST_RSP(%r12)
    pop %r15
    pop %r14
    pop %r13
    pop %r12
    pop %rbx
    pop %rbp
    ret
    .size xmn_leave_entry, .-xmn_leave_entry

    .globl xmn_abandon
    .hidden xmn_abandon
    .type xmn_abandon, @function
xmn_abandon:                  // host mode; host FS is already loaded, reloading it is harmless
    mov %rdi, %r12
    mov BASE_RSP(%r12), %rsp
    fninit
    fldcw GUEST_CW(%r12)
    jmp .Lunwind
    .size xmn_abandon, .-xmn_abandon

    .globl xmn_thunk_entry
    .hidden xmn_thunk_entry
    .type xmn_thunk_entry, @function
xmn_thunk_entry:              // guest stack: thunk index, return address, arguments...
    mov %esp, %r9d
    mov %fs:TEB_THREAD, %r11
    mov HOST_RSP(%r11), %rsp
    sub $FRAME_BYTES, %rsp
    SAVE_XMM %rsp
    mov %eax, R_EAX(%rsp)
    mov %ecx, R_ECX(%rsp)
    mov %edx, R_EDX(%rsp)
    mov %ebx, R_EBX(%rsp)
    mov %esi, R_ESI(%rsp)
    mov %edi, R_EDI(%rsp)
    mov %ebp, R_EBP(%rsp)
    mov 4(%r9), %eax
    mov %eax, R_EIP(%rsp)
    lea 8(%r9), %eax
    mov %eax, R_ESP(%rsp)     // address of the first argument
    mov (%r9), %r13d          // index
    mov %r11, %r12
    cld
    fnstcw GUEST_CW(%r12)
    fldcw HOST_CW(%r12)
    LOAD_HOST_FS %r12
    mov %r12, %rdi
    mov %rsp, %rsi
    mov %r13d, %edx
    call xmn_dispatch         // returns the argument bytes to pop
    mov %rsp, %rsi
    mov R_ESP(%rsi), %r8d
    add %rax, %r8
    fldcw GUEST_CW(%r12)
    LOAD_GUEST_FS %r12
    JUMP_GUEST
    .size xmn_thunk_entry, .-xmn_thunk_entry

    .section .note.GNU-stack,"",@progbits
