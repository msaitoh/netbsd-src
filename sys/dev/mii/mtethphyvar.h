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

#ifndef _DEV_MII_MTETHPHYVAR_H_
#define	 _DEV_MII_MTETHPHYVAR_H_

#include <sys/sysctl.h>

#include <dev/mii/mii.h>
#include <dev/mii/miivar.h>

/* Convert VND1_LSTAT register value to ETHER_MDI_STAT_*. */
#define MTETHPHY_LSTAT_2_ETHER_MDI_STAT(lstat)			\
	(((lstat) & VND1_LSTAT_MDIX) ?				\
	    ETHER_MDI_STAT_MDIX : ETHER_MDI_STAT_MDI)

struct mtethphy_mmds {
	uint16_t daddr;
	u_int	from;
	u_int	to;
};

/* Locking notes:
 *
 *	m:		MII lock (== ifmedia lock)
 *	::		unlocked, stable
 */
struct mtethphy_softc {
	struct mii_softc sc_mii;	/* m: */
	struct sysctllog *sc_clog;	/* :: */
	struct mtethphy_mmds *sc_mmdtbl; /* :: */
	uint32_t sc_debug_flags;	/* :: */
	u_int sc_mmdtbl_nent;		/* :: Number of entries in mmdtbl */
	u_int sc_dshift_traincycle;	/* :: training cycle of downshift */
	u_int sc_eth_mdi_status;	/* m: ETHER_MDI_STAT_* value */
	uint16_t sc_hw_mdi_control;	/* m: HW reg config value for MDI */
	bool sc_downshift;		/* :: */
};

struct mtethphy_regtab_cl22 {
	uint16_t addr;
	uint16_t clear;
	uint16_t set;
};

struct mtethphy_regtab_cl45 {
	uint16_t mmd;
	uint16_t addr;
	uint16_t clear;
	uint16_t set;
};

struct mtethphy_regtab_tkr {
	uint8_t channel;
	uint8_t node;
	uint8_t addr;
	uint32_t clear;
	uint32_t set;
};

#define INIT_REGNAME_MAXLEN	64

#define MTGPHY_REGINIT_TYPE_CL22	0
#define MTGPHY_REGINIT_TYPE_CL45	1
#define MTGPHY_REGINIT_TYPE_TKR		2

struct mtethphy_init_table {
	u_int type;
	const char name[INIT_REGNAME_MAXLEN];
	union {
		struct mtethphy_regtab_cl22 cl22ent;
		struct mtethphy_regtab_cl45 cl45ent;
		struct mtethphy_regtab_tkr tkrent;
	};
};

#define GENTBL_CL22_WR(register, val)					\
	.type = MTGPHY_REGINIT_TYPE_CL22,				\
	.name = #register,						\
	.cl22ent.addr = (register),					\
	.cl22ent.clear = 0xffff, .cl22ent.set = (val)

#define GENTBL_CL22_MOD(register, clrbits, setbits)			\
	.type = MTGPHY_REGINIT_TYPE_CL22,				\
	.name = #register,						\
	.cl22ent.addr = (register),					\
	.cl22ent.clear = (clrbits), .cl22ent.set = (setbits)

#define GENTBL_CL22_SET(register, setbits)				\
	.type = MTGPHY_REGINIT_TYPE_CL22,				\
	.name = #register,						\
	.cl22ent.addr = (register),					\
	.cl22ent.set = (setbits)

#define GENTBL_CL22_CLR(register, clrbits)				\
	.type = MTGPHY_REGINIT_TYPE_CL22,				\
	.name = #register,						\
	.cl22ent.addr = (register),					\
	.cl22ent.clear = (clrbits)

#define GENTBL_CL45_WR(mmdval, register, val)				\
	.type = MTGPHY_REGINIT_TYPE_CL45,				\
	.name = #register,						\
	.cl45ent.mmd = MDIO_MMD_ ##mmdval,				\
	.cl45ent.addr = register,					\
	.cl45ent.clear = 0xffff, .cl45ent.set = (val)

#define GENTBL_CL45_MOD(mmdval, register, clrbits, setbits)		\
	.type = MTGPHY_REGINIT_TYPE_CL45,				\
	.name = #register,						\
	.cl45ent.mmd = MDIO_MMD_ ##mmdval,				\
	.cl45ent.addr = register,					\
	.cl45ent.clear = (clrbits), .cl45ent.set = (setbits)

#define GENTBL_CL45_SET(mmdval, register, setbits)			\
	.type = MTGPHY_REGINIT_TYPE_CL45,				\
	.name = #register,						\
	.cl45ent.mmd = MDIO_MMD_ ##mmdval,				\
	.cl45ent.addr = register,					\
	.cl45ent.set = (setbits)

#define GENTBL_CL45_CLR(mmdval, register, clrbits)			\
	.type = MTGPHY_REGINIT_TYPE_CL45,				\
	.name = #register,						\
	.cl45ent.mmd = MDIO_MMD_ ##mmdval,				\
	.cl45ent.addr = register,					\
	.cl45ent.clear = (clrbits),

#define GENTBL_TKR_WR(chval, nodeval, register, val)			\
	.type = MTGPHY_REGINIT_TYPE_TKR,				\
	.name = #register,						\
	.tkrent.channel = DEBUG_IO_CHAN_ ##chval,			\
	.tkrent.node = DEBUG_IO_NODE_ ##nodeval,			\
	.tkrent.addr = (register),					\
	.tkrent.clear = 0xffffffff, .tkrent.set = (val)

#define GENTBL_TKR_MOD(chval, nodeval, register, clrbits, setbits)	\
	.type = MTGPHY_REGINIT_TYPE_TKR,				\
	.name = #register,						\
	.tkrent.channel = DEBUG_IO_CHAN_ ##chval,			\
	.tkrent.node = DEBUG_IO_NODE_ ##nodeval,			\
	.tkrent.addr = (register),					\
	.tkrent.clear = (clrbits), .tkrent.set = (setbits)

#define GENTBL_TKR_SET(chval, nodeval, register, setbits)		\
	.type = MTGPHY_REGINIT_TYPE_TKR,				\
	.name = #register,						\
	.tkrent.channel = DEBUG_IO_CHAN_ ##chval,			\
	.tkrent.node = DEBUG_IO_NODE_ ##nodeval,			\
	.tkrent.addr = (register),					\
	.tkrent.set = (setbits)

#define GENTBL_TKR_CLR(chval, nodeval, register, clrbits)		\
	.type = MTGPHY_REGINIT_TYPE_TKR,				\
	.name = #register,						\
	.tkrent.channel = DEBUG_IO_CHAN_ ##chval,			\
	.tkrent.node = DEBUG_IO_NODE_ ##nodeval,			\
	.tkrent.addr = (register),					\
	.tkrent.clear = (clrbits)

/* The following two macros are used by mtethphy_tkr_*(). */
#define TKR_READ	true
#define TKR_WRITE	false

int	mtethphy_tkr_io(struct mii_softc *, bool, uint8_t, uint8_t, uint8_t);
int	mtethphy_tkr_read_paged(struct mii_softc *, uint8_t, uint8_t, uint8_t,
    uint32_t *);
int	mtethphy_tkr_write_paged(struct mii_softc *, uint8_t, uint8_t, uint8_t,
    uint32_t);
int	mtethphy_tkr_modify_paged(struct mii_softc *, uint8_t, uint8_t,
    uint8_t, uint32_t, uint32_t);
int	mtethphy_tkr_read(struct mii_softc *, uint8_t, uint8_t, uint8_t,
    uint32_t *);
int	mtethphy_tkr_write(struct mii_softc *, uint8_t, uint8_t, uint8_t,
    uint32_t);
int	mtethphy_reginit_from_table(struct mtethphy_softc *,
    struct mtethphy_init_table *, u_int);
void	mtethphy_downshift_control(struct mtethphy_softc *);
int	mtethphy_sysctl_downshift(SYSCTLFN_ARGS);
void	mtethphy_mdi_control(struct mtethphy_softc *);
int	mtethphy_sysctl_mdi_control(SYSCTLFN_ARGS);
int	mtethphy_sysctl_mdi_status(SYSCTLFN_ARGS);
int	mtethphy_sysctl_debug_flags(SYSCTLFN_ARGS);
int	mtethphy_sysctl_debug(SYSCTLFN_ARGS);
void	mtethphy_dumpregs(struct mtethphy_softc *, bool);
int	mtethphy_sysctl_reset(SYSCTLFN_ARGS);

#endif /* _DEV_MII_MTETHPHYVAR_H_ */
