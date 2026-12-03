.syntax unified
.arch armv7-a

.section .vectors, "ax"
.global _start
_start:
    b   reset_handler
    b   .
    b   .
    b   .
    b   .
    b   .
    b   .
    b   .

.section .text
.global reset_handler
reset_handler:
    ldr  r0, =_start
    mcr  p15, 0, r0, c12, c0, 0     /* VBAR：向量表基址 */
    isb
    ldr  sp, =0x48000000            /* virt 机器 DRAM 内的一段栈 */
    bl   main
hang:
    b   hang
