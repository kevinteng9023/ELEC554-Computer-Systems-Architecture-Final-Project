    .option norvc
    .option norelax
    .text
    .globl _start
    .type _start, @function
_start:
    lui  x5, 0x80001      # Input array at 0x80001000, as specified at link time.
    addi x6, x0, 4        # Four words.
    addi x7, x0, 0        # Running sum.
loop:
    lw   x28, 0(x5)
    add  x7, x7, x28
    addi x5, x5, 4
    addi x6, x6, -1
    bne  x6, x0, loop
    sw   x7, 0(x5)        # Write 10 at 0x80001010.
    lw   x10, 0(x5)       # Confirm the value by reading it back.
done:
    jal  x0, done         # Stop with the debugger before executing this loop.
    .size _start, .-_start

    .data
    .balign 4
inputs:
    .word 1, 2, 3, 4
result:
    .word 0
