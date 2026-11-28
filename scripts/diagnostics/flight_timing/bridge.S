# NTSC-U observer. Each entry runs with the game's original stack depth.
.set mips3
.set noreorder
.set noat
.text
.macro storage reg
    lui \reg,0xa068
    ori \reg,\reg,0xd000
.endm

.macro start_event id
    sd $t8,16($at)
    sw $t9,24($at)
    mfc0 $t9,$9
    j bridge
    ori $t8,$zero,\id
.endm

# The displaced addiu sp,sp,-N runs in the entry jump's delay slot. These
# two slots belong to that function's still-unused outgoing argument area.
.macro framed label,id
.globl \label
\label:
    sd $at,0($sp)
    mfc0 $at,$12
    nop
    sw $at,8($sp)
    ori $at,$at,1
    xori $at,$at,1
    mtc0 $at,$12
    nop
    nop
    nop
    storage $at
    sd $t8,0($at)
    sd $t9,8($at)
    ld $t8,0($sp)
    lw $t9,8($sp)
    start_event \id
.endm

# a,b are overwritten by the two original instructions replayed on return.
# No stack slot of the interrupted caller is used at an internal or leaf site.
.macro scratch label,id,a,b
.globl \label
\label:
    mfc0 \a,$12
    nop
    ori \b,\a,1
    xori \b,\b,1
    mtc0 \b,$12
    nop
    nop
    nop
    storage \b
    sd $t8,0(\b)
    sd $t9,8(\b)
    or $t8,$at,$zero
    or $t9,\a,$zero
    or $at,\b,$zero
    start_event \id
.endm

scratch frame_entry,0,$t3,$t0
framed update_entry,1
scratch shot_entry,2,$t6,$v0
framed passes_away_entry,3
framed fall_entry,4
scratch contact_entry,5,$t4,$s0
framed remove_entry,6
framed free_entry,7

bridge:
    sd $sp,32($at)
    sd $ra,40($at)
    sd $v0,48($at)
    sd $v1,56($at)
    sd $a0,64($at)
    sd $a1,72($at)
    sd $a2,80($at)
    sd $a3,88($at)
    sd $t0,96($at)
    sd $t1,104($at)
    sd $t2,112($at)
    sd $t3,120($at)
    sd $t4,128($at)
    sd $t5,136($at)
    sd $t6,144($at)
    sd $t7,152($at)
    mfhi $t0
    mflo $t1
    sd $t0,160($at)
    sd $t1,168($at)
    sd $gp,176($at)
    sd $s0,184($at)
    sd $s1,192($at)
    sd $s2,200($at)
    sd $s3,208($at)
    sd $s4,216($at)
    sd $s5,224($at)
    sd $s6,232($at)
    sd $s7,240($at)
    sd $fp,248($at)
    lui $sp,0x8068
    ori $sp,$sp,0xeff0
    sw $t9,16($sp)
    sw $s2,20($sp)
    or $a2,$a1,$zero
    or $a1,$a0,$zero
    or $a0,$t8,$zero
    or $a3,$ra,$zero
    jal flight_hook
    nop
    or $k0,$v0,$zero
    storage $at
    ld $t0,160($at)
    ld $t1,168($at)
    mthi $t0
    mtlo $t1
    ld $gp,176($at)
    ld $s0,184($at)
    ld $s1,192($at)
    ld $s2,200($at)
    ld $s3,208($at)
    ld $s4,216($at)
    ld $s5,224($at)
    ld $s6,232($at)
    ld $s7,240($at)
    ld $fp,248($at)
    ld $t0,96($at)
    ld $t1,104($at)
    ld $t2,112($at)
    ld $t3,120($at)
    ld $t4,128($at)
    ld $t5,136($at)
    ld $t6,144($at)
    ld $t7,152($at)
    ld $t8,0($at)
    ld $t9,8($at)
    ld $v0,48($at)
    ld $v1,56($at)
    ld $a0,64($at)
    ld $a1,72($at)
    ld $a2,80($at)
    ld $a3,88($at)
    ld $ra,40($at)
    ld $sp,32($at)
    lw $k1,24($at)
    ld $at,16($at)
    jr $k0
    mtc0 $k1,$12

.globl frame_resume
frame_resume:
    mfc0 $t3,$9
    j V4_FRAME_CONTINUATION
    lui $t0,0xa068

#ifdef JFG_WORKLOAD_TIMING
.globl wait_return_entry
wait_return_entry:
    sd $t8,0($sp)
    lui $t8,%hi(wait_return_count)
    mfc0 $ra,$9
    sw $ra,%lo(wait_return_count)($t8)
    ld $t8,0($sp)
    lw $ra,0x14($sp)
    j 0x8004dd7c
    addiu $sp,$sp,0x28
#endif

#ifdef JFG_TASK_IRQS
# The original JAL link and its event-number delay slot are preserved.
# send_mesg overwrites t1 and t2 before either incoming value is used.
.macro irq_stamp label,off
.globl \label
\label:
    lui $t1,%hi(task_irq+\off)
    addiu $t1,$t1,%lo(task_irq+\off)
    mfc0 $t2,$9
    nop
    sw $t2,0($t1)
    lw $t2,4($t1)
    nop
    addiu $t2,$t2,1
    j 0x800755b0
    sw $t2,4($t1)
.endm
irq_stamp irq_sp_entry,0
irq_stamp irq_dp_entry,8
#endif
