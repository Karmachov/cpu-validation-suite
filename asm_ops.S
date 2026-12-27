# asm_ops.S - Step 3: ASSEMBLY (x86-64, AT&T syntax: "op source, destination")
#
# Linux calling convention: the first arguments arrive in
#   %rdi, %rsi, %rdx, %rcx, %r8, %r9

    .text

# void asm_add128(uint64_t a_lo, uint64_t a_hi,
#                 uint64_t b_lo, uint64_t b_hi, uint64_t out[2]);
#
# Adds two 128-bit numbers using 64-bit registers.
# ADD sets the carry flag if the low half overflows.
# ADC adds the high halves AND that carry.
    .globl asm_add128
    .type  asm_add128, @function
asm_add128:
    addq  %rdx, %rdi        # low  = a_lo + b_lo   (sets carry)
    adcq  %rcx, %rsi        # high = a_hi + b_hi + carry
    movq  %rdi, (%r8)       # out[0] = low
    movq  %rsi, 8(%r8)      # out[1] = high
    ret
    .size asm_add128, .-asm_add128

# void asm_mul128(uint64_t a, uint64_t b, uint64_t out[2]);
#
# MUL multiplies %rax by its operand.
# The 128-bit answer lands in %rdx (high) and %rax (low).
    .globl asm_mul128
    .type  asm_mul128, @function
asm_mul128:
    movq  %rdx, %rcx        # save the out pointer: MUL overwrites %rdx
    movq  %rdi, %rax
    mulq  %rsi              # %rdx:%rax = a * b
    movq  %rax, (%rcx)      # out[0] = low
    movq  %rdx, 8(%rcx)     # out[1] = high
    ret
    .size asm_mul128, .-asm_mul128

    .section .note.GNU-stack,"",@progbits
