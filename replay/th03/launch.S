// Executes the original OP.BAK as an MZ program. DOSBox's shell accepts
// only COM, EXE and BAT names; the DOS exec service accepts the MZ header.
.code16
.section .text
.global launcher
launcher:
    movw %cs, %ax
    movw %ax, %ds
    movw %ax, %es
    cli
    movw %ax, %ss
    movw $0x1000, %sp
    sti
    movw %ax, (parameters - launcher + 0x104)
    movw %ax, (parameters - launcher + 0x108)
    movw %ax, (parameters - launcher + 0x10c)
    movw $0x100, %bx
    movb $0x4a, %ah
    int $0x21
    jc failed
    movw $(name - launcher + 0x100), %dx
    movw $(parameters - launcher + 0x100), %bx
    movw $0x4b00, %ax
    int $0x21
    jc failed
    movb $0x4d, %ah
    int $0x21
    movb $0x4c, %ah
    int $0x21
failed:
    movw $0x4c02, %ax
    int $0x21
parameters:
    .word 0, 0x80, 0, 0x5c, 0, 0x6c, 0
name:
    .asciz "OP.BAK"
