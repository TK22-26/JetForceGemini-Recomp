# Replaces the final jump of the verified v4 loader after its original copy.
.set noreorder
.set noat
.text
.globl copy_flight_observer
copy_flight_observer:
    lui $t7,0xb1ff
    ori $t7,$t7,0x8000
    lui $t8,0xa068
    ori $t8,$t8,0x2000
    lui $t9,0xa068
    ori $t9,$t9,0x7000
1:
    lw $at,0($t7)
    addiu $t7,$t7,4
    sw $at,0($t8)
    addiu $t8,$t8,4
    bne $t8,$t9,1b
    nop
    sync
    lui $t7,0x8068
    ori $t7,$t7,0x2000
    lui $t8,0x8068
    ori $t8,$t8,0x7000
2:
    cache 0x11,0($t7)
    cache 0x10,0($t7)
    addiu $t7,$t7,16
    bne $t7,$t8,2b
    nop
    lui $t7,0x8068
    jr $t7
    nop
