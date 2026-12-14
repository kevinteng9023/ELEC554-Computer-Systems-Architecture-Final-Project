.option norvc
.section .text
.globl _start
.globl success
_start:
  lui  x10, 0x80001
  addi x11, x10, 32
  addi x12, x10, 128
  addi x13, x10, 96
  addi x14, x12, 24
  addi x15, x12, 48
  .word 0x0005008b
  .word 0x0005a08b
  .word 0x0006a88b
  .word 0x0010c08b
  .word 0x0010d08b
  .word 0x0010e10b
  .word 0x0006348b
  .word 0x00073c8b
  .word 0x0007910b

  addi x5, x10, 256
  addi x6, x0, 66
compare:
  lbu  x7, 0(x12)
  lbu  x28, 0(x5)
  bne  x7, x28, failure
  addi x5, x5, 1
  addi x12, x12, 1
  addi x6, x6, -1
  bne  x6, x0, compare
success:
  jal x0, success
failure:
  jal x0, failure

.section .data
  .short 1, 2, 3, 4, 5, 6, 7, 8, 10
  .org 32
  .short 1, 2, -1, 2, -1, 1
  .org 96
  .short 2, -1, 1
  .org 128
  .fill 66, 1, 0x55
  .org 256
  .quad 2, 8, 13, 5, 7, 10
  .short 2, 4, -2, -1, -2, 1, 1, 2, -1
