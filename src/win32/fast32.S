// 32-bit guest versions of the kernel32 calls that the C runtime makes around almost every allocation, errno access and
// file operation. They follow the host versions in kernel32.cpp exactly; a contended critical section continues there.
// The two jumps through 0x12345678 get the address of the host thunk when kernel32.cpp copies the code.
    .text
    .code32
    .globl xmn_kernel32_begin, xmn_kernel32_end
    .globl xmn_kernel32_get_last_error, xmn_kernel32_set_last_error, xmn_kernel32_tls_get, xmn_kernel32_tls_set
    .globl xmn_kernel32_enter, xmn_kernel32_leave, xmn_kernel32_enter_slow, xmn_kernel32_wake
    .hidden xmn_kernel32_begin, xmn_kernel32_end
    .hidden xmn_kernel32_get_last_error, xmn_kernel32_set_last_error, xmn_kernel32_tls_get, xmn_kernel32_tls_set
    .hidden xmn_kernel32_enter, xmn_kernel32_leave, xmn_kernel32_enter_slow, xmn_kernel32_wake
#define TEB_THREAD_ID 0x24
#define TEB_LAST_ERROR 0x34
#define TEB_TLS 0xe10
// struct CriticalSection
#define RECURSION 8
#define OWNER 12
#define NEXT 16
#define SERVING 20

xmn_kernel32_begin:
    .balign 16
xmn_kernel32_get_last_error:
    mov %fs:TEB_LAST_ERROR, %eax
    ret
    .balign 16
xmn_kernel32_set_last_error:
    mov 4(%esp), %eax
    mov %eax, %fs:TEB_LAST_ERROR
    ret $4
    .balign 16
xmn_kernel32_tls_get:
    mov 4(%esp), %ecx
    xor %eax, %eax
    mov %eax, %fs:TEB_LAST_ERROR
    cmp $64, %ecx
    jae 1f
    mov %fs:TEB_TLS(,%ecx,4), %eax
1:  ret $4
    .balign 16
xmn_kernel32_tls_set:
    mov 4(%esp), %ecx
    xor %eax, %eax
    cmp $64, %ecx
    jae 1f
    mov 8(%esp), %edx
    mov %edx, %fs:TEB_TLS(,%ecx,4)
    inc %eax
1:  ret $8
    .balign 16
xmn_kernel32_enter:
    mov 4(%esp), %edx
    mov %fs:TEB_THREAD_ID, %ecx
    cmp %ecx, OWNER(%edx)
    jne 1f
    incl RECURSION(%edx)
    ret $4
1:  mov SERVING(%edx), %eax          // free when nobody holds or waits for a ticket
    cmp %eax, NEXT(%edx)
    jne xmn_kernel32_enter_slow
    lea 1(%eax), %ecx
    lock cmpxchgl %ecx, NEXT(%edx)
    jne xmn_kernel32_enter_slow
    mov %fs:TEB_THREAD_ID, %ecx
    mov %ecx, OWNER(%edx)
    movl $1, RECURSION(%edx)
    ret $4
xmn_kernel32_enter_slow:
    mov $0x12345678, %eax
    jmp *%eax
    .balign 16
xmn_kernel32_leave:
    mov 4(%esp), %edx
    mov %fs:TEB_THREAD_ID, %ecx
    cmp %ecx, OWNER(%edx)
    jne 1f
    decl RECURSION(%edx)
    jnz 1f
    movl $0, OWNER(%edx)
    mov $1, %eax
    lock xaddl %eax, SERVING(%edx)
    inc %eax
    cmp %eax, NEXT(%edx)
    jne xmn_kernel32_wake
1:  ret $4
xmn_kernel32_wake:
    mov $0x12345678, %eax
    jmp *%eax
xmn_kernel32_end:
    .code64
    .section .note.GNU-stack,"",@progbits
