/*	$NetBSD: miivar.h,v 1.75 2022/08/14 20:34:26 riastradh Exp $	*/

/*-
 * Copyright (c) 1998, 1999, 2000, 2001, 2020 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Jason R. Thorpe of the Numerical Aerospace Simulation Facility,
 * NASA Ames Research Center.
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

#ifndef _DEV_MII_MIIVAR_H_
#define	_DEV_MII_MIIVAR_H_

#include <sys/queue.h>
#include <sys/callout.h>
#include <sys/condvar.h>

#include <dev/mii/mdio.h>
#include <dev/mii/mii.h>
#include <dev/mii/mii_verbose.h>

/*
 * Media Independent Interface data structure definitions.
 */

struct ifnet;
struct mii_softc;

/*
 * Callbacks from MII layer into network interface device driver.
 */
/* Clause 22. The MII Management interface */
typedef	int (*mii_readreg_t)(device_t, int, int, uint16_t *);
typedef	int (*mii_writereg_t)(device_t, int, int, uint16_t);
typedef	void (*mii_statchg_t)(struct ifnet *);
/* Clause 45. The MDIO interface. */
typedef	int (*mii_mmd_readreg_t)(device_t, uint16_t, uint16_t, uint16_t,
    uint16_t *);
typedef	int (*mii_mmd_writereg_t)(device_t, uint16_t, uint16_t, uint16_t,
    uint16_t);

/*
 * A network interface driver has one of these structures in its softc.
 * It is the interface from the network interface driver to the MII
 * layer.
 *
 * LOCKING
 * =======
 *
 * The MII shares the lock with its ifmedia (which in turn shares the
 * lock with its driver).
 *
 * MII routines can be called from a driver's interrupt handler, as well
 * as via administrative input (e.g. ifmedia_ioctl()).  We therefore require
 * that most MII APIs are called with the ifmedia lock HELD.  (See below.)
 *
 * Field markings and the corresponding locks:
 *
 * m:	ifmedia lock
 * ::	unlocked, stable
 */
struct mii_data {
	struct ifmedia mii_media;	/* m: media information */
	struct ifnet *mii_ifp;		/* :: pointer back to interface */

	kcondvar_t mii_probe_cv;	/* m: serialize probing the MII */
	u_int mii_probe_waiters;	/* m: # threads waiting to probe */
	int mii_flags;			/* m: misc. flags; see below */

	/*
	 * m: For network interfaces with multiple PHYs, a list of all
	 * PHYs is required so they can all be notified when a media
	 * request is made.
	 */
	LIST_HEAD(mii_listhead, mii_softc) mii_phys;
	u_int mii_instance;

	/* m: PHY driver fills this in with active media status. */
	int mii_media_status;
	u_int mii_media_active;

	/* :: Calls from MII layer into network interface driver. */
	mii_readreg_t mii_readreg;
	mii_writereg_t mii_writereg;
	mii_statchg_t mii_statchg;
	mii_mmd_readreg_t mii_mmd_readreg;
	mii_mmd_writereg_t mii_mmd_writereg;
};
typedef struct mii_data mii_data_t;

#define	mii_lock(mii)		ifmedia_lock(&(mii)->mii_media)
#define	mii_unlock(mii)		ifmedia_unlock(&(mii)->mii_media)
#define	mii_locked(mii)		ifmedia_locked(&(mii)->mii_media)

/*
 * Functions provided by the PHY to perform various functions.
 */
struct mii_phy_funcs {
	int (*pf_service)(struct mii_softc *, struct mii_data *, int);
	void (*pf_status)(struct mii_softc *);
	void (*pf_reset)(struct mii_softc *);
};

/*
 * Requests that can be made to the downcall.
 */
#define	MII_TICK	1	/* once-per-second tick */
#define	MII_MEDIACHG	2	/* user changed media; perform the switch */
#define	MII_POLLSTAT	3	/* user requested media status; fill it in */
#define	MII_DOWN	4	/* interface is down */

/*
 * Each PHY driver's softc has one of these as the first member.
 * XXX This would be better named "phy_softc", but this is the name
 * XXX BSDI used, and we would like to have the same interface.
 */
struct mii_softc {
	device_t mii_dev;		/* generic device glue */

	LIST_ENTRY(mii_softc) mii_list;	/* m: entry on parent's PHY list */

	uint32_t mii_mpd_oui;		/* :: the PHY's OUI (MII_OUI())*/
	uint32_t mii_mpd_model;		/* :: the PHY's model (MII_MODEL())*/
	uint32_t mii_mpd_rev;		/* :: the PHY's revision (MII_REV())*/
	int mii_phy;			/* :: our MII address */
	int mii_offset;			/* :: first PHY, second PHY, etc. */
	u_int mii_inst;			/* :: instance for ifmedia */

	/* :: Our PHY functions. */
	const struct mii_phy_funcs *mii_funcs;

	struct mii_data *mii_pdata;	/* :: pointer to parent's mii_data */

	int mii_flags;			/* m: misc. flags; see below */
	uint16_t mii_capabilities;	/* :: capabilities from BMSR */
	uint16_t mii_extcapabilities;	/* :: extended caps from EXTSR */
	uint32_t mii_mdio_mmds;		/* :: MMD existence bitmask */
	int mii_ticks;			/* m: MII_TICK counter */
	int mii_anegticks;		/* m: ticks before retrying aneg */

	union {
		struct callout mii_nway_ch;	/* m: NWAY callout */
		kcondvar_t mii_nway_cv;
	};

	u_int mii_media_active;		/* m: last active media */
	int mii_media_status;		/* m: last active status */
};
typedef struct mii_softc mii_softc_t;

/* Default mii_anegticks values. */
#define	MII_ANEGTICKS		5
#define	MII_ANEGTICKS_GIGE	10
#define	MII_ANEGTICKS_2P5GE	15	/* Rough value */

/* mii_flags */
#define	MIIF_INITDONE	__BIT(0)	/* has been initialized (mii_data) */
#define	MIIF_NOISOLATE	__BIT(1)	/* do not isolate the PHY */
#define	MIIF_NOLOOP	__BIT(2)	/* no loopback capability */
#define	MIIF_DOINGAUTO	__BIT(3)	/* doing autonegotiation (mii_softc) */
#define MIIF_AUTOTSLEEP	__BIT(4)	/* use kpause(), not callout() */
#define MIIF_HAVEFIBER	__BIT(5)	/* from parent: has fiber interface */
#define	MIIF_HAVE_GTCR	__BIT(6)	/* has 100base-T2/1000base-T CR */
#define	MIIF_IS_1000X	__BIT(7)	/* is a 1000BASE-X device */
#define	MIIF_DOPAUSE	__BIT(8)	/* advertise PAUSE capability */
#define	MIIF_IS_HPNA	__BIT(9)	/* is a HomePNA device */
#define	MIIF_FORCEANEG	__BIT(10)	/* force auto-negotiation */
#define	MIIF_PROBING	__BIT(11)	/* PHY probe in-progress */
#define	MIIF_EXITING	__BIT(12)	/* MII is exiting */
#define	MIIF_RXID	__BIT(13)	/* add RX delay */
#define	MIIF_TXID	__BIT(14)	/* add TX delay */
#define	MIIF_HAVE_CL45	__BIT(15)	/* have Clause 45 registers */
#define	MIIF_CL45_ONLY	__BIT(16)	/* Clause 45 only. No clause 22 regs */
#define	MIIF_INDIRECT_CL45 __BIT(17)	/* has clause 22 MMDACR & MMDAADR */

#define	MIIF_FLAGBITS	"\20"						\
	"\1INITDONE"	"\2NOISOLATE"	"\3NOLOOP"	"\4DOINGAUTO"	\
	"\5AUTOSLEEP"	"\6HAVEFIBER"	"\7HAVE_GTCR"	"\10IS_1000X"	\
	"\11DOPAUSE"	"\12IS_HPNA"	"\13FORCEANEG"	"\14PROBING"	\
	"\15EXITING"	"\16RXID"	"\17TXID"	"\20HAVE_CL45"	\
	"\21CL45_ONLY"	"\22INDIRECT_CL45"

#define	MIIF_INHERIT_MASK (MIIF_NOISOLATE | MIIF_NOLOOP | MIIF_AUTOTSLEEP)

/*
 * Special `locators' passed to mii_attach().  If one of these is not
 * an `any' value, we look for *that* PHY and configure it.  If both
 * are not `any', that is an error, and mii_attach() will panic.
 */
#define	MII_OFFSET_ANY		-1
#define	MII_PHY_ANY		-1

/*
 * Used to attach a PHY to a parent.
 */
struct mii_attach_args {
	struct mii_data *mii_data;	/* pointer to parent data */
	int mii_phyno;			/* MII address */
	uint16_t mii_id1;		/* PHY ID register 1 */
	uint16_t mii_id2;		/* PHY ID register 2 */
	uint16_t mii_capmask;		/* capability mask from BMSR */
	uint32_t mii_flags;		/* flags from parent */
};
typedef struct mii_attach_args mii_attach_args_t;

/*
 * Used to match a PHY.
 */
struct mii_phydesc {
	uint32_t mpd_oui;		/* the PHY's OUI */
	uint32_t mpd_model;		/* the PHY's model */
	const char *mpd_name;		/* the PHY's name */
};

#define MII_PHY_DESC(a, b) { MII_OUI_ ## a, MII_MODEL_ ## a ## _ ## b, \
        MII_STR_ ## a ## _ ## b }
#define MII_PHY_END     { 0, 0, NULL }

/*
 * An array of these structures map MII media types to BMCR/ANAR settings.
 */
struct mii_media {
	uint16_t mm_bmcr;		/* BMCR settings for this media */
	uint16_t mm_anar;		/* ANAR settings for this media */
	uint16_t mm_gtcr;		/* 100base-T2 or 1000base-T CR */
};

enum {
	MII_MEDIA_NONE = 0,
	MII_MEDIA_10_T,
	MII_MEDIA_10_T_FDX,
	MII_MEDIA_100_T4,
	MII_MEDIA_100_TX,
	MII_MEDIA_100_TX_FDX,
	MII_MEDIA_1000_X,
	MII_MEDIA_1000_X_FDX,
	MII_MEDIA_1000_T,
	MII_MEDIA_1000_T_FDX,
	MII_MEDIA_2500_T_FDX,
	MII_MEDIA_1000_KX_FDX,
	MII_MEDIA_2500_KX_FDX,
	MII_MEDIA_5000_KR_FDX,
	MII_MEDIA_5000_T_FDX,
	MII_MEDIA_10G_SR,
	MII_MEDIA_10G_LR,
	MII_MEDIA_10G_ER,
	MII_MEDIA_10G_LX4,
	MII_MEDIA_10G_SW,
	MII_MEDIA_10G_LW,
	MII_MEDIA_10G_EW,
	MII_MEDIA_10G_KR,
	MII_MEDIA_10G_KX4,
	MII_MEDIA_10G_T,
	MII_MEDIA_10G_LRM,
	MII_MEDIA_10G_CX4,
	MII_MEDIA_25G_ER,
	MII_MEDIA_25G_LR,
	MII_MEDIA_25G_T,
	MII_MEDIA_25G_SR,
	MII_MEDIA_25G_CR,
	MII_MEDIA_25G_CR_S,
	MII_MEDIA_25G_KR,
	MII_MEDIA_25G_KR_S,
	MII_MEDIA_40G_T,
	MII_MEDIA_40G_ER4,
	MII_MEDIA_40G_FR,
	MII_MEDIA_40G_LR4,
	MII_MEDIA_40G_SR4,
	MII_MEDIA_40G_CR4,
	MII_MEDIA_40G_KR4,
	MII_MEDIA_50G_ER,
	MII_MEDIA_50G_LR,
	MII_MEDIA_50G_FR,
	MII_MEDIA_50G_SR,
	MII_MEDIA_50G_CR,
	MII_MEDIA_50G_KR,
	MII_MEDIA_100G_CR4,
	MII_MEDIA_100G_KR4,
	MII_MEDIA_100G_KP4,
	MII_MEDIA_100G_ER4,
	MII_MEDIA_100G_LR4,
	MII_MEDIA_100G_SR10,
	MII_MEDIA_100G_CR10,
	MII_MEDIA_100G_SR4,
	MII_MEDIA_100G_SR2,
	MII_MEDIA_100G_CR2,
	MII_MEDIA_100G_KR2,
	MII_MEDIA_100G_ZR,
	MII_MEDIA_100G_LR1,
	MII_MEDIA_100G_FR1,
	MII_MEDIA_100G_DR,
	MII_MEDIA_200G_ER4,
	MII_MEDIA_200G_LR4,
	MII_MEDIA_200G_FR4,
	MII_MEDIA_200G_DR4,
	MII_MEDIA_200G_SR4,
	MII_MEDIA_200G_CR4,
	MII_MEDIA_200G_KR4,
	MII_MEDIA_400G_ER8,
	MII_MEDIA_400G_LR4_6,
	MII_MEDIA_400G_FR4,
	MII_MEDIA_400G_SR4P2,
	MII_MEDIA_400G_SR8,
	MII_MEDIA_400G_LR8,
	MII_MEDIA_400G_FR8,
	MII_MEDIA_400G_DR4,
	MII_MEDIA_400G_SR16,
	MII_MEDIA_10_T1S,
	MII_MEDIA_10_T1L,
	MII_MEDIA_100_T1,
	MII_MEDIA_1000_T1,
	MII_MEDIA_2P5G_T1,
	MII_MEDIA_5G_T1,
	MII_MEDIA_10G_T1,

	MII_NMEDIA
};

#ifdef _KERNEL

#define	PHY_READ(p, r, v)					    \
	(*(p)->mii_pdata->mii_readreg)(device_parent((p)->mii_dev), \
	    (p)->mii_phy, (r), (v))

#define	PHY_WRITE(p, r, v)					     \
	(*(p)->mii_pdata->mii_writereg)(device_parent((p)->mii_dev), \
	    (p)->mii_phy, (r), (v))

/* Read clause 22 register. */
/* Write clause 22 register. */
static inline int
phy_modify(struct mii_softc *sc, uint16_t regnum, uint16_t clear, uint16_t set)
{
	uint16_t reg;
	int rv;

	rv = PHY_READ(sc, regnum, &reg);
	if (rv != 0)
		return rv;

	reg &= ~clear;
	reg |= set;

	return PHY_WRITE(sc, regnum, reg);
}

#define MMD_DIRECT_READ(p, da, rn, vp)					\
	(*(p)->mii_pdata->mii_mmd_readreg)(device_parent((p)->mii_dev), \
	    (p)->mii_phy, (da), (rn), (vp))

#define MMD_DIRECT_WRITE(p, da, rn, v)					\
	(*(p)->mii_pdata->mii_mmd_writereg)(device_parent((p)->mii_dev), \
	    (p)->mii_phy, (da), (rn), (v))

/* Return true if the MMD exists. */
static inline bool
mii_mmd_exist(struct mii_softc *sc, u_int mmd)
{

	return (sc->mii_mdio_mmds & (1 << mmd));
}

/*
 * Setup MMD indirect access. Set device address and register number.
 * "addr" variable takes an address ORed with the function (MMDACR_FN_*).
 *
 */
static inline int
mmd_indirect(struct mii_softc *sc, uint16_t daddr, uint16_t regnum)
{
	int rv;

	if ((sc->mii_flags & MIIF_INDIRECT_CL45) == 0)
		return -1;

	/*
	 * Set the MMD device address and set the access mode (function)
	 * to address.
	 */
	if ((rv = PHY_WRITE(sc, MII_MMDACR, (daddr & ~MMDACR_FUNCMASK))) != 0)
		return rv;

	/* Set the register number */
	if ((rv = PHY_WRITE(sc, MII_MMDAADR, regnum)) != 0)
		return rv;

	/* Set the access mode (function) */
	rv = PHY_WRITE(sc, MII_MMDACR, daddr);

	return rv;
}

static inline int
mmd_indirect_read(struct mii_softc *sc, uint16_t daddr, uint16_t regnum,
    uint16_t *valp)
{
	int rv;

	if ((sc->mii_flags & MIIF_INDIRECT_CL45) == 0)
		return -1;

	if ((rv = mmd_indirect(sc, daddr, regnum)) != 0)
		return rv;

	return PHY_READ(sc, MII_MMDAADR, valp);
}

static inline int
mmd_indirect_write(struct mii_softc *sc, uint16_t daddr, uint16_t regnum,
    uint16_t val)
{
	int rv;

	if ((sc->mii_flags & MIIF_INDIRECT_CL45) == 0)
		return -1;

	if ((rv = mmd_indirect(sc, daddr, regnum)) != 0)
		return rv;

	return PHY_WRITE(sc, MII_MMDAADR, val);
}

static inline int
mmd_read(struct mii_softc *sc, uint16_t daddr, uint16_t regnum,
    uint16_t *valp)
{
	int rv;

	if (*sc->mii_pdata->mii_mmd_readreg != NULL)
		rv = MMD_DIRECT_READ(sc, daddr, regnum, valp);
	else
		rv = mmd_indirect_read(sc, daddr | MMDACR_FN_DATA,
		    regnum, valp);
	return rv;
}

static inline int
mmd_write(struct mii_softc *sc, uint16_t daddr, uint16_t regnum,
    uint16_t val)
{
	int rv;

	if (*sc->mii_pdata->mii_mmd_writereg != NULL)
		rv = MMD_DIRECT_WRITE(sc, daddr, regnum, val);
	else
		rv = mmd_indirect_write(sc, daddr | MMDACR_FN_DATA,
		    regnum, val);
	return rv;
}

static inline int
mmd_modify(struct mii_softc *sc, uint16_t daddr, uint16_t regnum,
    uint16_t clr, uint16_t set)
{
	uint16_t reg;
	int rv;

	rv = mmd_read(sc, daddr, regnum, &reg);
	if (rv != 0)
		return rv;

	reg &= ~clr;
	reg |= set;

	return mmd_write(sc, daddr, regnum, reg);
}

static inline int
mmd_setbits(struct mii_softc *sc, uint16_t daddr, uint16_t regnum,
    uint16_t set)
{
	uint16_t reg;
	int rv;

	rv = mmd_read(sc, daddr, regnum, &reg);
	if (rv != 0)
		return rv;

	reg |= set;

	return mmd_write(sc, daddr, regnum, reg);
}

static inline int
mmd_clrbits(struct mii_softc *sc, uint16_t daddr, uint16_t regnum,
    uint16_t clr)
{
	uint16_t reg;
	int rv;

	rv = mmd_read(sc, daddr, regnum, &reg);
	if (rv != 0)
		return rv;

	reg &= ~clr;

	return mmd_write(sc, daddr, regnum, reg);
}

/* MII must be LOCKED. */
#define	PHY_SERVICE(p, d, o) \
	(*(p)->mii_funcs->pf_service)((p), (d), (o))
#define	PHY_STATUS(p) \
	(*(p)->mii_funcs->pf_status)((p))
#define	PHY_RESET(p) \
	(*(p)->mii_funcs->pf_reset)((p))

/* MII must be UNLOCKED */
void	mii_attach(device_t, struct mii_data *, int, int, int, int);
void	mii_detach(struct mii_data *, int, int);

/* MII must be LOCKED. */
int	mii_mediachg(struct mii_data *);
void	mii_tick(struct mii_data *);
void	mii_pollstat(struct mii_data *);
void	mii_down(struct mii_data *);
int	mii_ifmedia_change(struct mii_data *);

void	mii_aprint_flags(struct mii_softc *);
uint16_t mii_anar(struct ifmedia_entry *);

/* MII must be UNLOCKED */
int	mii_phy_activate(device_t, enum devact);
int	mii_phy_detach(device_t, int);
bool	mii_phy_resume(device_t, const pmf_qual_t *);

const struct mii_phydesc *mii_phy_match(const struct mii_attach_args *,
	    const struct mii_phydesc *);

/* MII must be UNLOCKED */
void	mii_phy_add_media(struct mii_softc *);
void	mii_phy_add_media_cl22(struct mii_softc *, const char *);
void	mii_phy_add_media_cl45(struct mii_softc *, const char *);
void	mii_phy_delete_media(struct mii_softc *);

/* MII must be LOCKED */
void	mii_phy_setmedia(struct mii_softc *);
int	mii_phy_auto(struct mii_softc *);
int	mii_phy_auto_restart(struct mii_softc *);
void	mii_phy_reset(struct mii_softc *);
void	mii_phy_down(struct mii_softc *);
int	mii_phy_tick(struct mii_softc *);

/* MII must be LOCKED */
void	mii_phy_status(struct mii_softc *);
void	mii_phy_update(struct mii_softc *, int);

/* MII must be LOCKED */
u_int	mii_phy_flowstatus(struct mii_softc *);

/* MII must be LOCKED */
void	ukphy_status(struct mii_softc *);

u_int	mii_oui(uint16_t, uint16_t);
#define	MII_OUI(id1, id2)	mii_oui(id1, id2)
#define	MII_MODEL(id2)		(((id2) & IDR2_MODEL) >> 4)
#define	MII_REV(id2)		((id2) & IDR2_REV)

/* Max length for phy's verbose oui+model */
#define	MII_MAX_DESCR_LEN	68

#endif /* _KERNEL */

#endif /* _DEV_MII_MIIVAR_H_ */
