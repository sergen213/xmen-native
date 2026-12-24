// 32-bit guest code for the setters that the game calls thousands of times per picture. A switch to 64-bit code and back costs
// more than their work, so these write directly into the device's State, or leave an object for the next host call to assign.
// fast.cpp copies this into guest memory and puts the address of the Fast structure into the first instruction of every
// function. With Fast::slow set, or with arguments that have to be refused, they continue in the ordinary thunk.
//
// Only eax, ecx, edx and the SSE registers may change. edx is Fast throughout. Offsets as in fast.cpp.
#define SLOW 0
#define DIRTY 4
#define ANY 8
#define TEXTURE_BITS 12
#define STREAM_BITS 16
#define OBJECT_BITS 20
#define RENDER_STATES 24
#define STAGE_STATES 28
#define SAMPLER_STATES 32
#define TRANSFORMS 36
#define VS_FLOAT 40
#define PS_FLOAT 44
#define RENDER_STATE_DIRTY 48
#define STAGE_STATE_DIRTY 52
#define THUNKS 56
#define TEXTURES 104
#define STREAMS 168
#define OBJECTS 360

#define DIRTY_VS_FLOAT 2
#define DIRTY_PS_FLOAT 4
#define DIRTY_PARAMS 32
#define DIRTY_FIXED_VERTEX 64
#define DIRTY_TEXTURES 128

.macro FUNCTION name
    .balign 16
    .globl xmn_fast32_\name
    .hidden xmn_fast32_\name
xmn_fast32_\name:
    mov $0x12345678, %edx
    cmpl $0, SLOW(%edx)
    jne 9f
.endm
// 9: continues in the thunk with the stack as it was at the entry.
.macro SLOW_PATH index
9:  jmp *(THUNKS + 4 * \index)(%edx)
.endm
// Sets the bits in ecx in Fast::dirty. Changes ebx.
.macro TOUCH
    mov DIRTY(%edx), %ebx
    and %ecx, %ebx
    cmp %ecx, %ebx
    je 6f
    lock orl %ecx, DIRTY(%edx)
6:
.endm

    .section .rodata
    .code32
    .balign 16
    .globl xmn_fast32_begin, xmn_fast32_end
    .hidden xmn_fast32_begin, xmn_fast32_end
xmn_fast32_begin:

// (this, state, value)
FUNCTION render_state
    mov 8(%esp), %eax
    cmp $256, %eax
    jae 9f
    push %ebx
    mov RENDER_STATES(%edx), %ecx
    mov 16(%esp), %ebx
    cmp %ebx, (%ecx,%eax,4)
    je 1f
    mov %ebx, (%ecx,%eax,4)
    mov RENDER_STATE_DIRTY(%edx), %ecx
    movzbl (%ecx,%eax), %ecx
    TOUCH
1:  pop %ebx
    xor %eax, %eax
    ret $12
SLOW_PATH 0

// (this, stage, state, value)
FUNCTION stage_state
    mov 8(%esp), %eax
    mov 12(%esp), %ecx
    cmp $8, %eax
    jae 9f
    cmp $33, %ecx
    jae 9f
    push %ebx
    imul $33, %eax, %eax
    add %ecx, %eax
    mov 20(%esp), %ebx
    push %ecx
    mov STAGE_STATES(%edx), %ecx
    cmp %ebx, (%ecx,%eax,4)
    mov %ebx, (%ecx,%eax,4)
    pop %ecx
    je 1f
    mov STAGE_STATE_DIRTY(%edx), %eax
    movzbl (%eax,%ecx), %ecx
    TOUCH
1:  pop %ebx
    xor %eax, %eax
    ret $16
SLOW_PATH 1

// (this, sampler, state, value)
FUNCTION sampler_state
    mov 8(%esp), %eax
    mov 12(%esp), %ecx
    cmp $16, %eax
    jae 9f
    cmp $14, %ecx
    jae 9f
    push %ebx
    imul $14, %eax, %eax
    add %ecx, %eax
    mov 20(%esp), %ebx
    mov SAMPLER_STATES(%edx), %ecx
    cmp %ebx, (%ecx,%eax,4)
    je 1f
    mov %ebx, (%ecx,%eax,4)
    mov $DIRTY_TEXTURES, %ecx
    TOUCH
1:  pop %ebx
    xor %eax, %eax
    ret $16
SLOW_PATH 2

// (this, which, matrix)
FUNCTION transform
    mov 8(%esp), %eax
    cmp $512, %eax
    jae 9f
    push %ebx
    mov 16(%esp), %ebx
    mov %eax, %ecx
    shl $6, %ecx
    add TRANSFORMS(%edx), %ecx
    pcmpeqd %xmm4, %xmm4
    .irp at, 0, 16, 32, 48
    movups \at(%ebx), %xmm0
    movups \at(%ecx), %xmm1
    pcmpeqd %xmm0, %xmm1
    pand %xmm1, %xmm4
    movups %xmm0, \at(%ecx)
    .endr
    pmovmskb %xmm4, %ecx
    cmp $0xffff, %ecx
    je 1f
    mov $DIRTY_FIXED_VERTEX, %ecx
    and $~1, %eax                 // view is 2, projection 3
    cmp $2, %eax
    jne 2f
    or $DIRTY_PARAMS, %ecx
2:  TOUCH
1:  pop %ebx
    xor %eax, %eax
    ret $12
SLOW_PATH 3

// (this, first, values, count)
.macro CONSTANTS name, base, limit, bit, index
FUNCTION \name
    mov 8(%esp), %eax
    mov 16(%esp), %ecx
    cmp $\limit, %eax
    jae 9f
    cmp $\limit, %ecx
    ja 9f
    push %ebx
    lea (%eax,%ecx), %ebx
    cmp $\limit, %ebx
    ja 8f
    shl $4, %eax
    add \base(%edx), %eax
    mov 16(%esp), %ebx
    test %ecx, %ecx
    jz 1f
    pcmpeqd %xmm4, %xmm4
2:  movups (%ebx), %xmm0
    movups (%eax), %xmm1
    pcmpeqd %xmm0, %xmm1
    pand %xmm1, %xmm4
    movups %xmm0, (%eax)
    add $16, %ebx
    add $16, %eax
    dec %ecx
    jnz 2b
    pmovmskb %xmm4, %ecx
    cmp $0xffff, %ecx
    je 1f
    mov $\bit, %ecx
    TOUCH
1:  pop %ebx
    xor %eax, %eax
    ret $16
8:  pop %ebx
SLOW_PATH \index
.endm
CONSTANTS vs_float, VS_FLOAT, 256, DIRTY_VS_FLOAT, 4
CONSTANTS ps_float, PS_FLOAT, 224, DIRTY_PS_FLOAT, 5

// Objects: the slot first, then its bit, then Fast::any. The host reads them in the opposite order.
// (this, sampler, texture)
FUNCTION texture
    mov 8(%esp), %eax
    cmp $16, %eax
    jae 9f
    mov 12(%esp), %ecx
    mov %ecx, TEXTURES(%edx,%eax,4)
    lock btsl %eax, TEXTURE_BITS(%edx)
    movl $1, ANY(%edx)
    xor %eax, %eax
    ret $12
SLOW_PATH 6

// (this, stream, buffer, offset, stride)
FUNCTION stream
    mov 8(%esp), %eax
    cmp $16, %eax
    jae 9f
    push %ebx
    lea (%eax,%eax,2), %ecx
    lea STREAMS(%edx,%ecx,4), %ecx
    mov 16(%esp), %ebx
    mov %ebx, (%ecx)
    mov 20(%esp), %ebx
    mov %ebx, 4(%ecx)
    mov 24(%esp), %ebx
    mov %ebx, 8(%ecx)
    lock btsl %eax, STREAM_BITS(%edx)
    movl $1, ANY(%edx)
    pop %ebx
    xor %eax, %eax
    ret $20
SLOW_PATH 7

// (this, object)
.macro OBJECT name, slot, index
FUNCTION \name
    mov 8(%esp), %ecx
    mov %ecx, (OBJECTS + 4 * \slot)(%edx)
    lock orl $(1 << \slot), OBJECT_BITS(%edx)
    movl $1, ANY(%edx)
    xor %eax, %eax
    ret $8
SLOW_PATH \index
.endm
OBJECT indices, 0, 8
OBJECT declaration, 1, 9
OBJECT vertex_shader, 2, 10
OBJECT pixel_shader, 3, 11
xmn_fast32_end:

    .section .note.GNU-stack,"",@progbits
