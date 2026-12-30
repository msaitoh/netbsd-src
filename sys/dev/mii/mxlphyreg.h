/*	$NetBSD$	*/

/*
 * Copyright (c) 2024 Internet Initiative Japan Inc.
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

#ifndef _DEV_MII_MXLPHYREG_H_
#define	_DEV_MII_MXLPHYREG_H_

/*
 * Clause 22 registers (in Clause 45 MMD 0).
 * Vendor specific registers.
 */
#define MXLPHY_STAT1	0x11
#define MXLPHY_CTL1	0x13
#define MXLPHY_CTL2	0x14
#define MXLPHY_ERRCNT	0x15
#define MXLPHY_MIISTAT	0x18
#define   MIISTAT_LS	__BIT(10)
#define   MIISTAT_MSRES	__BIT(9)
#define   MIISTAT_EEE	__BIT(8)

#define   MIISTAT_PS	__BITS(5, 4)
#define   MIISTAT_PS_NONE	0
#define   MIISTAT_PS_TX		1
#define   MIISTAT_PS_RX		2
#define   MIISTAT_PS_TXRX	3

#define   MIISTAT_DPX	__BIT(3)	/* Full Duplex */
#define   MIISTAT_SPEED	__BITS(2, 0)
#define   MIISTAT_SPEED_TEN	0
#define   MIISTAT_SPEED_FAST	1
#define   MIISTAT_SPEED_GIGA	2
#define   MIISTAT_SPEED_ANEG	3
#define   MIISTAT_SPEED_BZ2G5	4

#define MXLPHY_IMASK	0x19
#define MXLPHY_ISTAT	0x1a
#define MXLPHY_LED	0x1b
#define MXLPHY_FWV	0x1e
#define   FWV_REL	__BIT(15)
#define   FWV_MAJOR	__BITS(14, 8)
#define   FWV_MINOR	__BITS(7, 0)

/*
 * MDIO MMD
 * Vendor Specific 1
 */
#define MXLPHY_VND1_LSTAT	0xa2
#define   VND1_FDX		__BIT(5)

#define MXLPHY_LPI_CTRL	0x0121
#define   LPI_CTRL_MASK		__BITS(12, 8)

/*
 * MDIO MMD
 * Vendor Specific 2
 */
#define MXLPHY_VND2_LED_BASIC 0x21	   /* LED Basic Control */
#define MXLPHY_VND2_LEDON_DUR 0x22	   /* LED On Duration */
#define MXLPHY_VND2_LEDBLK_DUR 0x23   /* LED Blinking Duration */
#define MXLPHY_VND2_LED0_ON 0x24
#define   VND2_LED_ON_1000	  __BIT(0)
#define   VND2_LED_ON_100	  __BIT(1)
#define   VND2_LED_ON_10	  __BIT(2)
#define   VND2_LED_ON_DOWN	  __BIT(3)	/* Link down */
#define   VND2_LED_ON_FDX	  __BIT(4)
#define   VND2_LED_ON_HDX	  __BIT(5)
#define   VND2_LED_ON_FORCE	  __BIT(6)	/* Force LED On */
#define   VND2_LED_ON_2500	  __BIT(7)
#define   VND2_LED_ON_POLARITY  __BIT(14)
#define   VND2_LED_ENABLE	  __BIT(15)

#define MXLPHY_VND2_LED0_BLK 0x25
#define   VND2_LED_BLK_1000TX   __BIT(0)	/* Activity */
#define   VND2_LED_BLK_1000RX   __BIT(1)	/* Activity */
#define   VND2_LED_BLK_100TX	  __BIT(2)	/* Activity */
#define   VND2_LED_BLK_100RX	  __BIT(3)	/* Activity */
#define   VND2_LED_BLK_10TX	  __BIT(4)	/* Activity */
#define   VND2_LED_BLK_10RX	  __BIT(5)	/* Activity */
#define   VND2_LED_BLK_COLL	  __BIT(6)	/* Collision */
#define   VND2_LED_BLK_RX_CRC   __BIT(7)	/* RX CRC error */
#define   VND2_LED_BLK_RX_IDLE  __BIT(8)	/* RX Idle error */
#define   VND2_LED_BLK_FORCE	  __BIT(9)	/* Force LED Blink */
#define   VND2_LED_BLK_2500TX   __BIT(10)	/* Activity */
#define   VND2_LED_BLK_2500RX   __BIT(11)	/* Activity */
#define   VND2_LED_BLK_2500	  __BIT(12)	/* link */
#define   VND2_LED_BLK_1000	  __BIT(14)	/* link */
#define   VND2_LED_BLK_100	  __BIT(15)	/* link */

#define MXLPHY_VND2_LED1_ON 0x26
	  /* Bit definitions are the same as LED0's. */

#define MXLPHY_VND2_LED1_BLK 0x27
	  /* Bit definitions are the same as LED0's. */


#endif /* _DEV_MII_MXLPHYREG_H_ */
