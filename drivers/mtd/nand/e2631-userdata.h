/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __MTD_NAND_E2631_USERDATA_H
#define __MTD_NAND_E2631_USERDATA_H

/* Page-distinct pattern adapted from the E2631 PR #21 test. */
static inline void e2631_userdata_pattern(u8 *buf, unsigned int len, u32 row, bool retry)
{
	u32 state = row + 1;

	while (len--) {
		state ^= state << 13;
		state ^= state >> 17;
		state ^= state << 5;
		*buf++ = retry ? ~state : state;
	}
}

static inline bool e2631_userdata_media_failure(int ret)
{
	return ret == -EIO || ret == -EBADMSG;
}

#endif
