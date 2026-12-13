/* FM-1 Vita: a plain two-segment layout, as vita-elf-create wants it (text, then data 64 KiB-aligned).
 * The import stubs (.vitalink.fstubs.<library>) are left to the linker: one section per library. */
ENTRY(_start)
PHDRS { text PT_LOAD FLAGS(5); data PT_LOAD FLAGS(6); }
SECTIONS {
  . = 0x81000000;
  .text : { *(.text.start) *(.text .text.* .gnu.linkonce.t.*) *(.glue_7) *(.glue_7t) } :text
  .rodata : { *(.rodata .rodata.* .gnu.linkonce.r.*) } :text
  .ARM.extab : { *(.ARM.extab* .gnu.linkonce.armextab.*) } :text
  .ARM.exidx : { __exidx_start = .; *(.ARM.exidx* .gnu.linkonce.armexidx.*) __exidx_end = .; } :text
  . = ALIGN(0x10000);
  .data : { *(.data .data.* .gnu.linkonce.d.*) . = ALIGN(16); } :data   /* (padded: the Vita refuses a module whose data segment ends unaligned, 0x800F0516) */
  .preinit_array : { __preinit_array_start = .; KEEP(*(.preinit_array)) __preinit_array_end = .; } :data
  .init_array : { __init_array_start = .; KEEP(*(SORT(.init_array.*))) KEEP(*(.init_array)) __init_array_end = .; } :data
  .fini_array : { KEEP(*(.fini_array*)) . = ALIGN(16); } :data
  .bss (NOLOAD) : { . = ALIGN(16); __bss_start = .; *(.bss .bss.* .gnu.linkonce.b.* COMMON) . = ALIGN(4); __bss_end = .; } :data
  /DISCARD/ : { *(.comment) *(.ARM.attributes) *(.note*) }
}
