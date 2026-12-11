/*
******************************************************************************
**
**  File        : LinkerScript.ld
**
**  Author      : STM32CubeIDE
**
**  Abstract    : Linker script for STM32H7 series
**                128Kbytes FLASH and 1056Kbytes RAM
**
**                Set heap size, stack size and stack location according
**                to application requirements.
**
**                Set memory bank area and size if external memory is used.
**
**  Target      : STMicroelectronics STM32
**
**  Distribution: The file is distributed as is, without any warranty
**                of any kind.
**
*****************************************************************************
** @attention
**
** Copyright (c) 2021 STMicroelectronics.
** All rights reserved.
**
** This software is licensed under terms that can be found in the LICENSE file
** in the root directory of this software component.
** If no LICENSE file comes with this software, it is provided AS-IS.
**
****************************************************************************
*/

TARGET(binary)
INPUT (./mic_stomp_expansion_board/mic_stomp.bin)

OUTPUT_FORMAT("elf32-littlearm")

/* Entry Point */
ENTRY(Reset_Handler)

/* Highest address of the user mode stack */
/*_estack = ORIGIN(RAM_D1) + LENGTH(RAM_D1);    /* end of RAM */
_estack = ORIGIN(DTCMRAM) + LENGTH(DTCMRAM); /* end of ITCM RAM */
/* Generate a link error if heap and stack don't fit into RAM */
_Min_Heap_Size = 0x8000 ;      /* required amount of heap  */
_Min_Stack_Size = 0x4000 ; /* required amount of stack */

/* Specify the memory areas */
MEMORY
{
  FLASH (rx)     : ORIGIN = 0x08000000, LENGTH = 128K
  DTCMRAM (xrw)  : ORIGIN = 0x20000000, LENGTH = 128K
  RAM_D1 (xrw)   : ORIGIN = 0x24000000, LENGTH = 512K
  RAM_D2 (xrw)   : ORIGIN = 0x30000000, LENGTH = 288K
  RAM_D3 (xrw)   : ORIGIN = 0x38000000, LENGTH = 64K
  ITCMRAM (xrw)  : ORIGIN = 0x00000000, LENGTH = 64K
  SDRAM (xrw)    : ORIGIN = 0xC0000000, LENGTH = 64M
  QSPIFLASH (rx) : ORIGIN = 0x90000000, LENGTH = 8M
}

/* Define output sections */
SECTIONS
{
  /* The startup code goes first into FLASH */
  .isr_vector :
  {
    . = ALIGN(4);
    KEEP(*(.isr_vector)) /* Startup code */
    . = ALIGN(4);
  } >FLASH

  .qspi_static :  {
    KEEP(*(.sync_number_qspi))
  } > QSPIFLASH

_siqspicode = LOADADDR(.qspi_code);

  .qspi_code :
  {
    . = ALIGN(4);
		_sqspi_code = .;

		PROVIDE(__qspi_code_start = _sqspi_code);
    *uiLevel*(*.text*)
    *uiLevel*(*.text.*)
    *pipicofxui*(*.text*)
    *pipicofxui*(*.text.*)
    *(.text.*PiPicoFX*)
    *(.text.*PiPicoFxUi*)
    *(.ARM.extab*PiPicoFX*)
    *(.ARM.exidx*PiPicoFX*)
		*(.qspi_code)
		*(.qspi_code*)
    *(.qspi_fast_data)
		*(.qspi_fast_data*)
		. = ALIGN(4);
		_eqspi_code = .;

		PROVIDE(__qspi_code_end = _eqspi_code);
  } > RAM_D2 AT> QSPIFLASH


  .qspi_data : 
  {
    . = ALIGN(4);
		_sqspi_data = .;

		PROVIDE(__qspi_data_start_start = _sqspi_data);
		*(.qspi_data)
		*(.qspi_data*)
    *(.rodata.*PiPicoFX*)
    *uiLevel*(.rodata*)
    *uiLevel*(.rodata.*)
		. = ALIGN(4);
		_eqspi_data = .;

		PROVIDE(__qspi_data_end = _eqspi_data);
  } > QSPIFLASH
  . = ALIGN(4);


    . = ALIGN(4);
  _sidtcmdata = LOADADDR(.dtcm_data);
.dtcm_data : 
{
		. = ALIGN(4);
    _sdtcm_data = .;
    *(.dtcm_data)
    *(.dtcm_data*)
    . = ALIGN(4);
    _edtcm_data = .;
} > DTCMRAM AT> QSPIFLASH

  .qspi_slow_code :
  {
    . = ALIGN(4);
		_sqspi_slow_code = .;

		PROVIDE(__qspi_slow_code_start = _sqspi_slow_code);
		*(.qspi_slow_code)
		*(.qspi_slow_code*)
		. = ALIGN(4);
		_eqspi_slow_code = .;

		PROVIDE(__qspi_slow_code_end = _eqspi_slow_code);
  } > QSPIFLASH

  _siitcmcode = LOADADDR(.qspi_itcm_code);

  .qspi_itcm_code :
  {
    . = ALIGN(4);
    _sitcm_code = .;
    PROVIDE(__itcm_code_start = _sitcm_code);
    *(.qspi_itcm_code)
    *(.qspi_itcm_code*)
    *nam_a2lite.o(.text.nam_a2lite_process .text.nam_la0*)
    *libm*.o(.text*)
    .  = ALIGN(4);
    _eitcm_code = .;
    PROVIDE(__itcm_code_end = _eitcm_code);
  } > ITCMRAM AT>QSPIFLASH


    . = ALIGN(4);
  _siflash_itcm_code = LOADADDR(.flash_itcm_code);
  .flash_itcm_code :
  {
    . = ALIGN(4);
    _sitcm_flash_code = .;
    PROVIDE(__itcm_flash_code_start = _sitcm_flash_code);
    *(.flash_itcm_code)
    *(.flash_itcm_code*)
    *lib*.o(.text*)
    *lib*.o(.text*)
    *arm*.o(.text*)
    *arm*.o(.text*)
    .  = ALIGN(4);
    _eitcm_flash_code = .;
    PROVIDE(__itcm_flash_code_end = _eitcm_flash_code);
  } > ITCMRAM AT>FLASH

   . = ALIGN(4);
  _siflash_dtcm_data = LOADADDR(.flash_dtcm_data);
  .flash_dtcm_data :
  {
    . = ALIGN(4);
    _sdtcm_flash_data = .;
    PROVIDE(__dtcm_flash_data_start = _sdtcm_flash_data);
    *libm*.o(.rodata)
    *libm*.o(.rodata*)
    . = ALIGN(4);
    _edtcm_flash_data = .;
    PROVIDE(__dtcm_flash_data_end = _edtcm_flash_data);
  } > DTCMRAM AT>FLASH

  /* The program code and other data goes into FLASH */
  .text :
  {
    . = ALIGN(4);
    KEEP(*(.sync_number_flash))
    *(.text)           /* .text sections (code) */
    *(.text*)          /* .text* sections (code) */
    *(.glue_7)         /* glue arm to thumb code */
    *(.glue_7t)        /* glue thumb to arm code */
    *(.eh_frame)

    KEEP (*(.init))
    KEEP (*(.fini))

    . = ALIGN(4);
    _etext = .;        /* define a global symbols at end of code */
  } >FLASH

  /* Constant data goes into FLASH */
  .rodata :
  {
    . = ALIGN(4);
    *(.rodata)         /* .rodata sections (constants, strings, etc.) */
    *(.rodata*)        /* .rodata* sections (constants, strings, etc.) */
    . = ALIGN(4);
  } >FLASH

  .ARM.extab   : { 
    *(.ARM.extab* .gnu.linkonce.armextab.*) 
  } >FLASH
  .ARM : {
    __exidx_start = .;
    *(.ARM.exidx*)
    __exidx_end = .;
  } >FLASH

  .preinit_array     :
  {
    PROVIDE_HIDDEN (__preinit_array_start = .);
    KEEP (*(.preinit_array*))
    PROVIDE_HIDDEN (__preinit_array_end = .);
  } >FLASH

  .init_array :
  {
    PROVIDE_HIDDEN (__init_array_start = .);
    KEEP (*(SORT(.init_array.*)))
    KEEP (*(.init_array*))
    PROVIDE_HIDDEN (__init_array_end = .);
  } >FLASH

  .fini_array :
  {
    PROVIDE_HIDDEN (__fini_array_start = .);
    KEEP (*(SORT(.fini_array.*)))
    KEEP (*(.fini_array*))
    PROVIDE_HIDDEN (__fini_array_end = .);
  } >FLASH

  /* used by the startup to initialize data */
  _sidata = LOADADDR(.data);

  .data_d2 :
  {
    _sdata_d2 = .;
    . = ALIGN(4);

    . = ALIGN(4);
    _edata_d2 = .;
  } >RAM_D2 AT> FLASH

  /* Initialized data sections goes into RAM, load LMA copy after code */
  .data :
  {
    . = ALIGN(4);
    _sdata = .;        /* create a global symbol at data start */
    *(.data)           /* .data sections */
    *(.data*)          /* .data* sections */
    *(.RamFunc)        /* .RamFunc sections */
    *(.RamFunc*)       /* .RamFunc* sections */
    . = ALIGN(4);
    _edata = .;        /* define a global symbol at data end */
  } >RAM_D1 AT> FLASH



  /* Uninitialized data section */
  . = ALIGN(4);
  .bss :
  {
    /* This is used by the startup in order to initialize the .bss section */
    _sbss = .;         /* define a global symbol at bss start */
    __bss_start__ = _sbss;
    *(.bss)
    *(.bss*)
    *(COMMON)

    . = ALIGN(4);
    _ebss = .;         /* define a global symbol at bss end */
    __bss_end__ = _ebss;
  } >RAM_D1
. = ALIGN(4);
  .sdram_bss (NOLOAD) :
	{
		. = ALIGN(4);
		_ssdram_bss = .;

		PROVIDE(__sdram_bss_start = _ssdram_bss);
		*(.sdram_bss)
		*(.sdram_bss*)
		. = ALIGN(4);
		_esdram_bss = .;

		PROVIDE(__sdram_bss_end = _esdram_bss);
	} > SDRAM

  . = ALIGN(4);
.dtcm_bss (NOLOAD) : 
{
		. = ALIGN(4);
    _sdtcm_bss = .;
    *(.dtcm_bss)
    *(.dtcm_bss*)
    . = ALIGN(4);
    _edtcm_bss = .;
} > DTCMRAM





    . = ALIGN(4);
  /* User_heap_stack section, used to check that there is enough RAM left */
  /*._user_heap_stack :
  {
    . = ALIGN(8);
    PROVIDE ( end = . );
    PROVIDE ( _end = . );
    . = . + _Min_Heap_Size;
    . = . + _Min_Stack_Size;
    . = ALIGN(8);
  } >RAM_D1
  */
._user_heap_stack :
  {
    . = ALIGN(8);
    PROVIDE ( end = . );
    PROVIDE ( _end = . );
    . = . + _Min_Heap_Size;
    . = . + _Min_Stack_Size;
    . = ALIGN(8);
  } >DTCMRAM


  /* Remove information from the standard libraries */
  /DISCARD/ :
  {
    libc.a ( * )
    libm.a ( * )
    libgcc.a ( * )
  }

  .ARM.attributes 0 : { *(.ARM.attributes) }
}


