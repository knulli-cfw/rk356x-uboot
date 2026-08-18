/* dbglog.h — tiny memory logger for blind (no-UART) U-Boot debugging.
 *
 * Appends text lines to a fixed DRAM buffer at DBGLOG_ADDR. Read it back after
 * Linux boots with the memdump tool:
 *     /tmp/memdump 0x20000000 0x80        (header is 16 bytes; ascii follows)
 * or just dump as text. The region MUST be reserved (no-map) in the kernel dtb
 * so Linux never clobbers it (uboot-dbglog@20000000).
 *
 * Layout at DBGLOG_ADDR:
 *   u32 magic ('DBG1'), u32 write_offset, u32 rsvd, u32 rsvd, then ascii log.
 */
#ifndef __DBGLOG_H__
#define __DBGLOG_H__

#include <common.h>
#include <vsprintf.h>
#include <linux/types.h>
#include <stdarg.h>

#define DBGLOG_ADDR  0x20000000UL
#define DBGLOG_SIZE  0x00100000UL
#define DBGLOG_MAGIC 0x44424731UL	/* 'DBG1' */

static void __attribute__((unused)) dbglog(const char *fmt, ...)
{
	volatile u32 *hdr = (volatile u32 *)DBGLOG_ADDR;
	char *buf = (char *)DBGLOG_ADDR;
	char tmp[192];
	va_list args;
	int n, i;
	u32 off;

	va_start(args, fmt);
	n = vsnprintf(tmp, sizeof(tmp), fmt, args);
	va_end(args);
	if (n < 0)
		return;
	if (n > (int)sizeof(tmp) - 1)
		n = sizeof(tmp) - 1;

	if (hdr[0] != DBGLOG_MAGIC) {
		hdr[0] = DBGLOG_MAGIC;
		hdr[1] = 16;	/* ascii starts after 16-byte header */
	}
	off = hdr[1];
	if (off < 16 || off >= DBGLOG_SIZE - 2)
		off = 16;
	for (i = 0; i < n && off < DBGLOG_SIZE - 2; i++)
		buf[off++] = tmp[i];
	buf[off++] = '\n';
	buf[off] = '\0';
	hdr[1] = off;
}

#endif /* __DBGLOG_H__ */
