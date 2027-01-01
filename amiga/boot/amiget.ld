SECTIONS
{
	. = 0;
	.text : { *(.entry) *(.text*) *(.rodata*) *(.data*) . = ALIGN(4); }
	_data_end = .;
	.bss : { *(.bss*) *(COMMON) . = ALIGN(4); }
	_end = .;
	/DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
