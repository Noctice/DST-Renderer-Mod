/* Win64 ABI. The small generated entries supply the name in R10.
   Keep the caller's stack arguments and return address in place. */
.text
.globl dr_forward
.seh_proc dr_forward
dr_forward:
    subq $136, %rsp
    .seh_stackalloc 136
    .seh_endprologue
    movq %rcx, 32(%rsp)
    movq %rdx, 40(%rsp)
    movq %r8,  48(%rsp)
    movq %r9,  56(%rsp)
    movaps %xmm0, 64(%rsp)
    movaps %xmm1, 80(%rsp)
    movaps %xmm2, 96(%rsp)
    movaps %xmm3, 112(%rsp)
    movq %r10, %rcx
    call dr_find_export
    movaps 64(%rsp), %xmm0
    movaps 80(%rsp), %xmm1
    movaps 96(%rsp), %xmm2
    movaps 112(%rsp), %xmm3
    movq 32(%rsp), %rcx
    movq 40(%rsp), %rdx
    movq 48(%rsp), %r8
    movq 56(%rsp), %r9
    addq $136, %rsp
    testq %rax, %rax
    je .Lmissing
    jmp *%rax
.Lmissing:
    ret
.seh_endproc
