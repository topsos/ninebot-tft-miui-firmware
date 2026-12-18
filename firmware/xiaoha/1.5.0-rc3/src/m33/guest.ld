SECTIONS {
         .text 0x0c310000 : { KEEP(*(.text.scan)) *(.text*) *(.rodata*) }
         .rw : { *(.data*) *(.bss*) *(COMMON) }
         ASSERT(SIZEOF(.rw) == 0, "不允许静态数据")
         /DISCARD/ : { *(.ARM.exidx* .ARM.extab* .comment*) }
        }
