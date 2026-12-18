/* DST 768513 x64. Each entry replays whole instructions up to the first
   untouched instruction. At startup C compares the actual assembled bytes
   against the client profile before enabling any animation interception. */
.text
.macro entry name
    .p2align 4
    .globl dr_original_\name
    .seh_proc dr_original_\name
dr_original_\name:
.endm

.macro resume name
    .globl dr_end_\name
dr_end_\name:
    jmp *dr_resume_\name(%rip)
    .seh_endproc
.endm

entry unload
    movq %rbx, 32(%rsp)
    pushq %rbp
    .seh_pushreg %rbp
    pushq %rsi
    .seh_pushreg %rsi
    pushq %rdi
    .seh_pushreg %rdi
    pushq %r12
    .seh_pushreg %r12
    pushq %r14
    .seh_pushreg %r14
    subq $64, %rsp
    .seh_stackalloc 64
    .seh_savereg %rbx, 136
    .seh_endprologue
resume unload

entry shutdown
    .byte 0x40  /* Original REX prefix on push rbx. */
    pushq %rbx
    .seh_pushreg %rbx
    subq $32, %rsp
    .seh_stackalloc 32
    .seh_endprologue
    movq 0x1b8(%rcx), %rbx
    testq %rbx, %rbx
    /* The game's conditional branch consumes these flags. */
resume shutdown

entry upload
    movq %rbx, 8(%rsp)
    .seh_savereg %rbx, 8
    movq %rbp, 16(%rsp)
    .seh_savereg %rbp, 16
    movq %rsi, 24(%rsp)
    .seh_savereg %rsi, 24
    .seh_endprologue
resume upload

entry lookup
    subq $40, %rsp
    .seh_stackalloc 40
    .seh_endprologue
    movq 0xb0(%rcx), %r10
    movq 8(%r10), %r9
resume lookup

entry draw
    movq %r9, 32(%rsp)
    movq %r8, 24(%rsp)
    movq %rdx, 16(%rsp)
    .seh_endprologue
resume draw
