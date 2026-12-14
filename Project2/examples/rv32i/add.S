    .option norvc
    .option norelax
    .text
    .globl _start
    .type _start, @function
_start:
    # Set x1 = 5 and x2 = 7 in the debugger before the first step.
    add x3, x1, x2
    add x0, x1, x2        # The architectural zero register must ignore the write.
    add x4, x0, x3        # Reading x0 must still return zero.
    # Set x1 = 0xffffffff and x2 = 1 in the debugger before the fourth step.
    add x5, x1, x2        # 32-bit wraparound.
    add x0, x0, x0        # The debugger stops before this instruction.
    .size _start, .-_start
