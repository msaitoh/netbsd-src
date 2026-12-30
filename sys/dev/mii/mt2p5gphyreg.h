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

#ifndef _DEV_MII_MT2P5GPHYREG_H_
#define	 _DEV_MII_MT2P5GPHYREG_H_

/*
 * Clause 22
 * Vendor specific registers.
 */

/*
 * Extended page 1 registers
 */

#define MT2P5GPHY_DOWNSHIFT_STAT 0x13
#define   DOWNSHIFT_STAT_DOWNTO1G	__BIT(2)
#define   DOWNSHIFT_STAT_DOWNTO100M	__BIT(1)

/*
 * MDIO MMD
 * Vendor Specific 1
 * See mtethphyreg.h for others.
 */
#define MT2P5GPHY_VND1_LPI_CTRL	0x0121
#define   VND1_LPI_CTRL_MASK	__BITS(12, 8)

#define MT2P5GPHY_VND1_PMAPMD_SPDABLTY 0x300
#define   VND1_SPDABLTY_100TX_HDX	__BIT(14)
#define   VND1_SPDABLTY_10T_HDX		__BIT(12)

/*
 * MDIO MMD
 * Vendor Specific 2
 * See mtethphyreg.h.
 */

#endif /* _DEV_MII_MT2P5GPHYREG_H_ */
