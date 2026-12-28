#ifndef _CMD_EDITOR_H_
#define _CMD_EDITOR_H_

#include <stdint.h>
#include "rtl837x_common.h"

// Position in the serial buffer up to which cmd_edit() has read
extern __xdata uint8_t l;

void cmd_editor_init(void) __banked;
void cmd_edit(void) __banked;

/*
 * Stores a character for the serial ISR. One place in the ring stays free,
 * so that a full ring differs from an empty one: a character that finds the
 * ring full is dropped, and nothing that is still to be read is overwritten.
 */
inline void sbuf_put(uint8_t c)
{
	uint8_t next = (sbuf_ptr + 1) & SBUF_MASK;

	if (next != l) {
		sbuf[sbuf_ptr] = c;
		sbuf_ptr = next;
	}
}

#endif
