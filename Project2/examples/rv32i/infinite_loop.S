    .option norvc
    .option norelax
    .section .text
    .globl _start
    .type _start, @function
_start:
    # Intentionally repeat one instruction. Only the instruction budget stops it.
    jal x0, _start
    .size _start, .-_start
