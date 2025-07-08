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

#ifndef _DEV_MII_AQRPHYREG_H_
#define	_DEV_MII_AQRPHYREG_H_

/*
 * MDIO MMD
 * PHY XS
 */
#define AQRPHY_PHYXS_VND_IFACE	0xe812

/*
 * MDIO MMD
 * Auto Negotiation
 */

#define AQRPHY_AN_VND_STAT1	0xc800
#define AQRPHY_AN_VND_STAT1_RATE __BITS(3, 1)
#define AQRPHY_AN_VND_STAT1_RATE_5G	5
#define AQRPHY_AN_VND_STAT1_RATE_2P5G	4
#define AQRPHY_AN_VND_STAT1_RATE_10G_T	3
#define AQRPHY_AN_VND_STAT1_RATE_1000_T	2
#define AQRPHY_AN_VND_STAT1_RATE_100_TX	1
#define AQRPHY_AN_VND_STAT1_RATE_10_T	0
#define AQRPHY_AN_VND_STAT1_FDX	__BIT(0)

/*
 * MDIO MMD
 * Vendor Specific 1
 */

#define AQRPHY_VND1_GLOFWID	0x0020

#define AQRPHY_VND1_GLOCFG_10M	0x0310
#define AQRPHY_VND1_GLOCFG_100M	0x031b
#define AQRPHY_VND1_GLOCFG_1G	0x031c
#define AQRPHY_VND1_GLOCFG_2P5G	0x031d
#define AQRPHY_VND1_GLOCFG_5G	0x031e
#define AQRPHY_VND1_GLOCFG_10G	0x031f

#define   VND1_GLOCFG_SERDES_MODE	__BITS(2, 0)
#define   VND1_GLOCFG_SERDES_XFI	0
#define   VND1_GLOCFG_SERDES_SGMII	3
#define   VND1_GLOCFG_SERDES_OCSGMII	4
#define   VND1_GLOCFG_SERDES_XFI5G	6
#define   VND1_GLOCFG_RATE_ADAPT	__BITS(8, 7)
#define   VND1_GLOCFG_RATE_ADAPT_NONE	0
#define   VND1_GLOCFG_RATE_ADAPT_USXGMII 1
#define   VND1_GLOCFG_RATE_ADAPT_PAUSE	2


/*
 * MDIO MMD
 * Vendor Specific 2
 */
#endif /* _DEV_MII_AQRPHYREG_H_ */
