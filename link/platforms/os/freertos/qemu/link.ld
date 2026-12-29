/* SPDX-FileCopyrightText: 2026 The Protobuf Project authors */
/* SPDX-License-Identifier: Apache-2.0 */
/* Memory map of the QEMU machine mps2-an385: code and the vector table at 0, 4 MB of RAM at 0x20000000 (here 256 KB are used). */
ENTRY(Reset_Handler)
MEMORY
{
  ROM (rx)  : ORIGIN = 0x00000000, LENGTH = 512K
  RAM (rwx) : ORIGIN = 0x20000000, LENGTH = 256K
}
SECTIONS
{
  .text :
  {
    KEEP(*(.isr_vector))
    *(.text .text.*)
    *(.rodata .rodata.*)
    . = ALIGN(4);
  } > ROM
  .ARM.exidx : { *(.ARM.exidx*) } > ROM
  _sidata = LOADADDR(.data);
  .data : { _sdata = .; *(.data .data.*) . = ALIGN(4); _edata = .; } > RAM AT > ROM
  .bss (NOLOAD) : { _sbss = .; *(.bss .bss.* COMMON) . = ALIGN(8); _ebss = .; } > RAM
  /* The main stack, used by interrupts and, before the scheduler, by main. */
  .stack (NOLOAD) : { . = ALIGN(8); . += 2K; _estack = .; } > RAM
  /DISCARD/ : { *(.note*) *(.comment) }
}
