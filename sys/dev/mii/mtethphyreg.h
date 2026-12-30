/*	$NetBSD$	*/

/*
 * Copyright (c) 2025 Internet Initiative Japan Inc.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef _DEV_MII_MTETHPHYREG_H_
#define	 _DEV_MII_MTETHPHYREG_H_

/*
 * Clause 22
 * Vendor specific registers.
 */

#define MTETHPHY_AUX_CSR	0x1d
#define   AUX_CSR_DUPLEX	__BIT(5)
#define   AUX_CSR_SPEED_1GPHY	__BITS(4, 3)	/* 2bits for 1G PHY */
#define   AUX_CSR_SPEED_2P5GPHY	__BITS(4, 2)	/* 3bits for 2.5G PHY */
#define   AUX_CSR_SPEED_10M		0
#define   AUX_CSR_SPEED_100M		1
#define   AUX_CSR_SPEED_1G		2
#define   AUX_CSR_SPEED_2P5G		3	/* 2.5G PHY only */

/* Page select */
#define MTETHPHY_PAGESEL	0x1f

/* Extended page 1 */
#define MTETHPHY_EXTEND_1_PAGE	0x0001

#define MTETHPHY_AUX_CSR_P1	0x14
#define   AUX_CSR_P1_DSHIFT_EN			__BIT(4)
/* For 1G PHY */
#define   AUX_CSR_P1_DSHIFT_TRAINCYCLE_1GPHY	__BITS(3, 2)	/* +2 cycles */
#define   AUX_CSR_P1_DSHIFT_TRAINCYCLE_1GPHY_OFFSET	2    /* Start from 2 */
#define   AUX_CSR_P1_DSHIFT_STAT_DOWNTO100M	__BIT(1)
/* For 2.5G PHY */
#define   AUX_CSR_P1_DSHIFT_TRAINCYCLE_2P5GPHY	__BITS(3, 0)

/* Debug page */
#define MTETHPHY_DEBUG_PAGE	0x52b5

#define MTETHPHY_DEBUG_IO	0x10
#define   DEBUG_IO_B15		__BIT(15)
#define   DEBUG_IO_READ		__BIT(13)
#define   DEBUG_IO_CHAN		__BITS(12, 11)
#define   DEBUG_IO_CHAN_ZERO		0x0
#define   DEBUG_IO_CHAN_PMA		0x1
#define   DEBUG_IO_CHAN_DSP		0x2
#define   DEBUG_IO_NODE		__BITS(10, 7)
#define   DEBUG_IO_NODE_SEVEN		0x7
#define   DEBUG_IO_NODE_DSP		0xd
#define   DEBUG_IO_NODE_PMA		0xf
#define   DEBUG_IO_DADDR	__BITS(6, 1)

#define MTETHPHY_DEBUG_LO	0x11
#define MTETHPHY_DEBUG_HI	0x12

/*
 * MDIO MMD
 * Vendor Specific 1
 */

#define MTETHPHY_VND1_LSTAT	0xa2
#define   VND1_LSTAT_MDIX	__BIT(6)
#define   VND1_LSTAT_FDX	__BIT(5)

#define MTETHPHY_VND1_MDIMDIX	0x0145
#define   MDIMDIX_MODE		__BITS(4, 3)
#define   MDIMDIX_MODE_AUTO	0	/* Auto MDI/MDI-X */
#define   MDIMDIX_MODE_AUTO2	1	/* Auto MDI/MDI-X (same?) */
#define   MDIMDIX_MODE_MDI	2	/* Force to MDI */
#define   MDIMDIX_MODE_MDIX	3	/* Force to MDI-X */

/*
 * MDIO MMD
 * Vendor Specific 2
 */
#define MTETHPHY_VND2_LED_BASIC 0x21	/* LED Basic Control */
#define MTETHPHY_VND2_LEDON_DUR 0x22	/* LED On Duration */
#define MTETHPHY_VND2_LEDBLK_DUR 0x23	/* LED Blinking Duration */
#define MTETHPHY_VND2_LED0_ON	0x24
#define   VND2_LED_ENABLE	__BIT(15)
#define   VND2_LED_ON_POLARITY	__BIT(14)
#define   VND2_LED_ON_2500	__BIT(7)
#define   VND2_LED_ON_FORCE	__BIT(6)	/* Force LED On */
#define   VND2_LED_ON_HDX	__BIT(5)
#define   VND2_LED_ON_FDX	__BIT(4)
#define   VND2_LED_ON_DOWN	__BIT(3)	/* Link down */
#define   VND2_LED_ON_10	__BIT(2)
#define   VND2_LED_ON_100	__BIT(1)
#define   VND2_LED_ON_1000	__BIT(0)

#define MTETHPHY_VND2_LED0_BLK	0x25
#define   VND2_LED_BLK_100	__BIT(15)	/* link */
#define   VND2_LED_BLK_1000	__BIT(14)	/* link */
#define   VND2_LED_BLK_2500	__BIT(12)	/* link */
#define   VND2_LED_BLK_2500RX	__BIT(11)	/* Activity */
#define   VND2_LED_BLK_2500TX   __BIT(10)	/* Activity */
#define   VND2_LED_BLK_FORCE	__BIT(9)	/* Force LED Blink */
#define   VND2_LED_BLK_RX_IDLE  __BIT(8)	/* RX Idle error */
#define   VND2_LED_BLK_RX_CRC   __BIT(7)	/* RX CRC error */
#define   VND2_LED_BLK_COLL	__BIT(6)	/* Collision */
#define   VND2_LED_BLK_10RX	__BIT(5)	/* Activity */
#define   VND2_LED_BLK_10TX	__BIT(4)	/* Activity */
#define   VND2_LED_BLK_100RX	__BIT(3)	/* Activity */
#define   VND2_LED_BLK_100TX	__BIT(2)	/* Activity */
#define   VND2_LED_BLK_1000RX   __BIT(1)	/* Activity */
#define   VND2_LED_BLK_1000TX   __BIT(0)	/* Activity */

#define MTETHPHY_VND2_LED1_ON	0x26
	  /* Bit definitions are the same as LED0's. */

#define MTETHPHY_VND2_LED1_BLK	0x27
	  /* Bit definitions are the same as LED0's. */

#endif /* _DEV_MII_MTETHPHYREG_H_ */
