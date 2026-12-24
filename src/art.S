.section .rodata
.globl art_bin
.balign 16
art_bin:
.incbin "assets/art.bin"
.section .note.GNU-stack,"",%progbits
