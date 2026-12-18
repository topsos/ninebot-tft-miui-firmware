/* 只对原车胎压扫描方及核对过的扫描时间参数选择主动模式。
 * 原函数继续管理启停、任务优先级、扫描参数下发和恢复。 */
.syntax unified
.thumb
.section .text.scan,"ax",%progbits
.macro scan_mode name, owner, interval, window, cached
.global \name
.type \name,%function
.thumb_func
\name:
.if \cached
    ldr r0, =0x340275f6
    movs r3, #0
.else
    mov r1, \interval
    movs r0, #0
.endif
    cmp \owner, #0
    bne 1f
    cmp.w \interval, #640
    bne 1f
    cmp.w \window, #320
    bne 1f
.if \cached
    movs r3, #1
.else
    movs r0, #1
.endif
1:  bx lr
.size \name,.-\name
.endm
scan_mode start_type, r5, r8, r6, 0
scan_mode start_cache, r5, r8, r6, 1
scan_mode update_type, r4, r6, r5, 0
scan_mode update_cache, r4, r6, r5, 1
.ltorg
