/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * debugport.c - lines to Emu68's debug log: every byte written to its
 * debug port comes out on the serial log.
 */
#ifdef __INTELLISENSE__
#include <clib/exec_protos.h>
#else
#include <proto/exec.h>
#endif

#include <exec/types.h>

#include <devtree.h>

#include "debugport.h"

/**
 * debug_port() - Find Emu68's debug port in the device tree.
 *
 * Return: the address that takes the bytes.
 */
static volatile UBYTE *debug_port(void)
{
	return CDT_GetDebugPort(OpenResource((CONST_STRPTR) "devicetree.resource"));
}

/**
 * putch() - RawDoFmt()'s character sink: one byte to the debug port.
 * @c:    the character
 * @port: the debug port
 */
static void putch(char c asm("d0"), APTR port asm("a3"))
{
	*(volatile UBYTE *)port = (UBYTE)c;
}

/**
 * debugport_puts() - A string to the debug log, as it is.
 * @s: the string
 */
void debugport_puts(const char *s)
{
	volatile UBYTE *port = debug_port();
	while (*s != 0)
		*port = (UBYTE)*s++;
}

/**
 * debugport_vprintf() - A formatted line to the debug log.
 * @fmt: RawDoFmt() format (%ld, %lu, %lx, %s)
 * @ap:  its arguments
 */
void debugport_vprintf(const char *fmt, va_list ap)
{
	RawDoFmt((CONST_STRPTR)fmt, (APTR)ap, (void (*)())putch, (APTR)debug_port());
}

/**
 * debugport_printf() - A formatted line to the debug log.
 * @fmt: RawDoFmt() format
 */
void debugport_printf(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	debugport_vprintf(fmt, ap);
	va_end(ap);
}
