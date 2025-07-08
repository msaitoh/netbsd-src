/*	$NetBSD:$	*/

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

/*	NetBSD: ukphy.c,v 1.55 2021/06/29 21:03:36 pgoyette Exp */

/*-
 * Copyright (c) 1998, 1999, 2000 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Jason R. Thorpe of the Numerical Aerospace Simulation Facility,
 * NASA Ames Research Center, and by Frank van der Linden.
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

/*
 * Driver for Aquantia 10G PHY(s).
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD:$");

#ifdef _KERNEL_OPT
#include "opt_mii.h"
#endif

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/device.h>
#include <sys/socket.h>
#include <sys/errno.h>
#include <sys/sysctl.h>

#include <net/if.h>
#include <net/if_media.h>

#include <dev/mii/mii.h>
#include <dev/mii/miivar.h>
#include <dev/mii/miidevs.h>
#include <dev/mii/mdio.h>
#include <dev/mii/mdiovar.h>
#include <dev/mii/aqrphyreg.h>
#include <dev/mii/aqrphyvar.h>

static int	aqrphymatch(device_t, cfdata_t, void *);
static void	aqrphyattach(device_t, device_t, void *);
static int	aqrphy_service(struct mii_softc *, struct mii_data *, int);
static void	aqrphy_status(struct mii_softc *);
static void	aqrphy_reset(struct mii_softc *);
static void	aqrphy_postreset(struct mii_softc *);
static void	aqrphy_sysctl_create(struct aqrphy_softc *);
static int	aqrphy_sysctl_debug(SYSCTLFN_ARGS);
static int	aqrphy_dumpreg_cl22(struct mii_softc *, uint16_t);
static int	aqrphy_dumpreg_cl45_fromto(struct mii_softc *, uint16_t,
    u_int, u_int);
static void	aqrphy_dumpregs(struct aqrphy_softc *, bool);


CFATTACH_DECL_NEW(aqrphy, sizeof(struct aqrphy_softc),
    aqrphymatch, aqrphyattach, mii_phy_detach, mii_phy_activate);

static const struct mii_phy_funcs aqrphy_funcs = {
	aqrphy_service, aqrphy_status, aqrphy_reset,
};

static const struct mii_phydesc aqrphys[] = {
	MII_PHY_DESC(AQUANTIA2, AQR1xx),
	MII_PHY_END,
};

static uint16_t glocfg[] = {
	AQRPHY_VND1_GLOCFG_10M,
	AQRPHY_VND1_GLOCFG_100M,
	AQRPHY_VND1_GLOCFG_1G,
	AQRPHY_VND1_GLOCFG_2P5G,
	AQRPHY_VND1_GLOCFG_5G,
	AQRPHY_VND1_GLOCFG_10G
};

static int
aqrphymatch(device_t parent, cfdata_t match, void *aux)
{
	struct mii_attach_args *ma = aux;

	if (mii_phy_match(ma, aqrphys) != NULL)
		return 10;

	return 0;
}

static void
aqrphyattach(device_t parent, device_t self, void *aux)
{
	struct aqrphy_softc *mtsc = device_private(self);
	struct mii_softc *sc = &mtsc->sc_mii;
	struct mii_attach_args *ma = aux;
	struct mii_data *mii = ma->mii_data;
	const struct mii_phydesc *mpd;
	uint16_t regval0, regval1;
//	int rv;

	mpd = mii_phy_match(ma, aqrphys);
	aprint_naive(": Media interface\n");
	aprint_normal(": %s, rev. %d\n", mpd->mpd_name, MII_REV(ma->mii_id2));

	sc->mii_dev = self;
	sc->mii_inst = mii->mii_instance;
	sc->mii_phy = ma->mii_phyno;
	sc->mii_mpd_oui = MII_OUI(ma->mii_id1, ma->mii_id2);
	sc->mii_mpd_model = MII_MODEL(ma->mii_id2);
	sc->mii_mpd_rev = MII_REV(ma->mii_id2);
	sc->mii_funcs = &aqrphy_funcs;
	sc->mii_pdata = mii;
	sc->mii_flags = ma->mii_flags;

	sc->mii_flags |= MIIF_HAVE_CL45 | MIIF_CL45_ONLY;

	mii_lock(mii);

	mmd_read(sc, MDIO_MMD_VND1, AQRPHY_VND1_GLOFWID, &regval0);
	aprint_normal(" Firmware ID: %08x\n", regval0);

	aqrphy_postreset(sc);

	PHY_READ(sc, MII_BMSR, &sc->mii_capabilities);
	sc->mii_capabilities &= ma->mii_capmask;

	if (sc->mii_capabilities & BMSR_EXTSTAT)
		PHY_READ(sc, MII_EXTSR, &sc->mii_extcapabilities);

	mdio_scanphy(sc);

	mmd_read(sc, MDIO_MMD_PMAPMD, MDIO_PMAPMD_TXDIS, &regval0);
	regval1 = regval0 & ~PMAPMD_TXDIS_GLOBAL_PMD;
	mmd_write(sc, MDIO_MMD_PMAPMD, MDIO_PMAPMD_TXDIS, regval1);
	aprint_debug_dev(self, "PMAPMD_TXDIS %04hx -> %04hx\n",
	    regval0, regval1);

#if 1
	for (u_int i = 0; i < __arraycount(glocfg); i++) {
		uint16_t serdes, radapt;
		mmd_read(sc, MDIO_MMD_VND1, glocfg[i], &regval0);
		serdes = __SHIFTOUT(regval0, VND1_GLOCFG_SERDES_MODE);
		radapt = __SHIFTOUT(regval0, VND1_GLOCFG_RATE_ADAPT);

		device_printf(self, "r[%u] = %04hx. serdes=%hu, radapt=%hu\n",
		    i, regval0, serdes, radapt);
	}
#endif

	mii_unlock(mii);

	mdio_listmmds(sc);

	mii_phy_add_media(sc);

	mii_aprint_flags(sc);

	aqrphy_sysctl_create(mtsc);
}

static int
aqrphy_service(struct mii_softc *sc, struct mii_data *mii, int cmd)
{
	struct ifmedia_entry *ife = mii->mii_media.ifm_cur;
	uint16_t reg;

	KASSERT(mii_locked(mii));

	switch (cmd) {
	case MII_POLLSTAT:
		/* If we're not polling our PHY instance, just return. */
		if (IFM_INST(ife->ifm_media) != sc->mii_inst)
			return 0;
		break;

	case MII_MEDIACHG:
		/*
		 * If the media indicates a different PHY instance,
		 * isolate ourselves.
		 */
		if (IFM_INST(ife->ifm_media) != sc->mii_inst) {
			PHY_READ(sc, MII_BMCR, &reg);
			PHY_WRITE(sc, MII_BMCR, reg | BMCR_ISO);
			return 0;
		}

		/* If the interface is not up, don't do anything. */
		if ((mii->mii_ifp->if_flags & IFF_UP) == 0)
			break;

		/* Try to power up the PHY in case it's down. */
		if (IFM_SUBTYPE(ife->ifm_media) != IFM_NONE) {
			PHY_READ(sc, MII_BMCR, &reg);
			if ((reg & BMCR_PDOWN) != 0) {
				reg &= ~(BMCR_PDOWN | BMCR_ISO);
				PHY_WRITE(sc, MII_BMCR, reg);
			}
		}

		mii_phy_setmedia(sc);

		if (IFM_SUBTYPE(ife->ifm_media) == IFM_NONE) {
			PHY_READ(sc, MII_BMCR, &reg);
			reg |= BMCR_PDOWN;
			PHY_WRITE(sc, MII_BMCR, reg);
		}

		break;

	case MII_TICK:
		/* If we're not currently selected, just return. */
		if (IFM_INST(ife->ifm_media) != sc->mii_inst)
			return 0;

		if (mii_phy_tick(sc) == EJUSTRETURN)
			return 0;
		break;

	case MII_DOWN:
		mii_phy_down(sc);
		return 0;
	}

	/* Update the media status. */
	mii_phy_status(sc);

	/* Callback if something changed. */
	mii_phy_update(sc, cmd);
	return 0;
}

/* Media status subroutine. */
void
aqrphy_status(struct mii_softc *sc)
{
	struct mii_data *mii = sc->mii_pdata;
	struct ifmedia_entry *ife = mii->mii_media.ifm_cur;
	uint16_t ctrl1, stat1, anctrl1;

	KASSERT(mii_locked(mii));

	mii->mii_media_status = IFM_AVALID;
	mii->mii_media_active = IFM_ETHER;

	mmd_read(sc, MDIO_MMD_PMAPMD, MDIO_PMAPMD_STAT1, &stat1);
	mmd_read(sc, MDIO_MMD_PMAPMD, MDIO_PMAPMD_STAT1, &stat1);
	if (stat1 & PMAPMD_STAT1_LINK)
		mii->mii_media_status |= IFM_ACTIVE;

#if 0
	PHY_READ(sc, MII_BMCR, &bmcr);
	if ((bmcr & BMCR_PDOWN) != 0) {
		mii->mii_media_active |= IFM_NONE;
		return;
	}
#endif

	mmd_read(sc, MDIO_MMD_PMAPMD, MDIO_PMAPMD_CTRL1, &ctrl1);
	if (ctrl1 & (PMAPMD_CTRL1_LOOP_REM | PMAPMD_CTRL1_LOOP_LOC))
		mii->mii_media_active |= IFM_LOOP;

	mmd_read(sc, MDIO_MMD_AN, MDIO_AN_CTRL1, &anctrl1);
	if (anctrl1 & AN_CTRL1_AUTOEN) {
		device_t dev = sc->mii_dev;
		uint16_t anstat1, vndstat1, multgtanstat;
		int rv;

		printf("%s: %04hx autoen\n", __func__, anctrl1);
		mmd_read(sc, MDIO_MMD_AN, MDIO_AN_STAT1, &anstat1);
		if ((anstat1 & AN_STAT1_AN_COMP) == 0) {
			printf("%s: %04hx not acomp\n", __func__, anstat1);
			/* Erg, still trying, I guess... */
			mii->mii_media_active |= IFM_NONE;
			return;
		}

		mmd_read(sc, MDIO_MMD_AN, AQRPHY_AN_VND_STAT1, &vndstat1);
		switch (__SHIFTOUT(vndstat1, AQRPHY_AN_VND_STAT1_RATE)) {
		case AQRPHY_AN_VND_STAT1_RATE_5G:
			mii->mii_media_active |= IFM_5000_T;
			break;
		case AQRPHY_AN_VND_STAT1_RATE_2P5G:
			mii->mii_media_active |= IFM_2500_T;
			break;
		case AQRPHY_AN_VND_STAT1_RATE_10G_T:
			mii->mii_media_active |= IFM_10G_T;
			break;
		case AQRPHY_AN_VND_STAT1_RATE_1000_T:
			mii->mii_media_active |= IFM_1000_T;
			break;
		case AQRPHY_AN_VND_STAT1_RATE_100_TX:
			mii->mii_media_active |= IFM_100_TX;
			break;
		case AQRPHY_AN_VND_STAT1_RATE_10_T:
			mii->mii_media_active |= IFM_10_T;
			break;
		default:
			device_printf(dev,
			    "Incorrect speed (VND_STAT1 = %04hx)\n", vndstat1);
		}
		if (vndstat1 & AQRPHY_AN_VND_STAT1_FDX)
			mii->mii_media_active |=
			    mii_phy_flowstatus(sc) | IFM_FDX; /* XXX flow */
		else
			mii->mii_media_active |= IFM_HDX;

		switch (IFM_SUBTYPE(mii->mii_media_active)) {
		case IFM_10G_T:
		case IFM_5000_T:
		case IFM_2500_T:
		case IFM_1000_T:
			rv = mmd_read(sc, MDIO_MMD_AN, MDIO_AN_MULTGT_ANSTAT,
			    &multgtanstat);
			if (rv != 0) {
				device_printf(dev, "failed to read "
				    "AN_MULTGT_ANSTAT(%d)\n", rv);
				break;
			}
			if (multgtanstat & AN_MULTGT_ANSTAT_MS_RES)
				mii->mii_media_active |= IFM_ETH_MASTER;
			break;
		default:
			break;
		}
	} else
		mii->mii_media_active = ife->ifm_media;
}

static void
aqrphy_sysctl_create(struct aqrphy_softc *mtsc)
{
	struct mii_softc *sc = &mtsc->sc_mii;
	device_t dev = sc->mii_dev;
	struct sysctllog **clog = &mtsc->sc_clog;
	const struct sysctlnode *rnode, *cnode;
	int rv;

	rv = sysctl_createv(clog, 0, NULL, &rnode, 0, CTLTYPE_NODE,
	    device_xname(dev),
	    SYSCTL_DESCR("control flags"),
	    NULL, 0, NULL, 0, CTL_HW, CTL_CREATE, CTL_EOL);
	if (rv != 0) {
		aprint_error_dev(dev, "Failed to create sysctl node.\n");
		return;
	}
	if (sysctl_createv(clog, 0, &rnode, &cnode, CTLFLAG_READWRITE,
		CTLTYPE_INT, "debug_dump",
		SYSCTL_DESCR("dump debug info"), aqrphy_sysctl_debug,
		0, (void *)mtsc, 0, CTL_CREATE, CTL_EOL) != 0)
		aprint_error_dev(dev, "could not create debug sysctl\n");
}

static int
aqrphy_sysctl_debug(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	struct aqrphy_softc *mtsc =
	    (struct aqrphy_softc *)node.sysctl_data;
	int val = 0;
	int rv;

	node.sysctl_data = &val;
	rv = sysctl_lookup(SYSCTLFN_CALL(&node));

	if ((rv != 0) || (newp == NULL))
		return rv;
	if (val == 1)
		aqrphy_dumpregs(mtsc, false);	/* Use table */
	else if (val == 2)
		aqrphy_dumpregs(mtsc, true);	/* Full */

	return 0;
}

static int
aqrphy_dumpreg_cl22(struct mii_softc *sc, uint16_t reg)
{
	struct mii_data *mii = sc->mii_pdata;
	uint16_t val;
	int rv;

	mii_lock(mii);
	rv = PHY_READ(sc, reg, &val);
	mii_unlock(mii);
	if (rv != 0) {
		printf("%04hx: NX\n", reg);
		return -1;
	}
	printf("%04hx: %04hx\n", reg, val);

	return 0;
}

static int
aqrphy_dumpreg_cl45_fromto(struct mii_softc *sc, uint16_t daddr,
    u_int fromreg, u_int toreg)
{
	struct mii_data *mii = sc->mii_pdata;
	uint16_t val;
	int rv;

	bool last_was_printed = true;
	u_int z_from = 0xffffffff;
	u_int z_to = 0xffffffff;

	for (u_int i = fromreg; i <= toreg; i++) {
		mii_lock(mii);
		rv = mmd_read(sc, daddr, i, &val);
		mii_unlock(mii);
		if (rv != 0) {
			if (!last_was_printed) {
				if ((z_from != z_to) || (i == toreg))
					printf("%hx: %04" PRIu32
					    "-%04" PRIu32": 0000\n",
					    daddr, z_from, z_to);
				else
					printf("%hx: %04" PRIu32
					    ": 0000\n",
					    daddr, z_from);
			}
			printf("%hx: %04hx: ERR\n", daddr, i);
			last_was_printed = true;
			z_from = i;
			z_to = i;
		} else {
			if (val == 0) {
				if (last_was_printed) {
					z_from = i;
					if (i == toreg)
						printf("%hx: %04" PRIu32
						    ": 0000\n",
						    daddr, z_from);
				} else if (i == toreg)
					printf("%hx: %04" PRIu32
					    "-%04" PRIu32
					    ": 0000\n",
					    daddr, z_from, i);
				z_to = i;
				last_was_printed = false;
			} else {
				if (!last_was_printed) {
					if ((z_from != z_to) || (i == toreg))
						printf("%hx: %04" PRIu32
						    "-%04" PRIu32
						    ": 0000\n",
						    daddr, z_from, z_to);
					else
						printf("%hx: %04" PRIu32
						    ": 0000\n",
						    daddr, z_from);
				}
				printf("%hx: %04" PRIu32
				    ": %04hx\n", daddr, i, val);
				last_was_printed = true;
			}
		}
	}

	return 0;
}

/*
 * This table lists the range in which registers are likely to be present.
 * It is made imaginatively based on the results obtained by dumping
 * registers, but there is no guarantee that there are no registers outside
 * this range. Clause 45.2 "MDIO interface registers" says reserved and
 * unsupported register bits shall return a value of 0 when read.
 * It's impossible to distinguish whether a register exist or not if the
 * value is 0.
 */
static struct aqrphy_mmds {
	uint16_t daddr;
	u_int	from;
	u_int	to;
} aqrphy_mmds[] = {
	{ 1, 0, 130 },
	{ 1, 32808, 34817 },
	{ 1, 49158, 64505 },
	{ 3, 0, 32 },
	{ 3, 49152, 63731 },
	{ 4, 0, 25 },
	{ 4, 49937, 55361 },
	{ 7, 0, 61 },
	{ 7, 49664, 60674 },
	{ 29, 0, 15 },
	{ 29, 49408, 51872 },
	{ 29, 53846, 53905 },
	{ 29, 55808, 56068 },
	{ 29, 65440, 65510 },
#if 0 /* Enable the following entries if you'd like to get very long dump. */
	{ 30, 0, 1542 },
	{ 30, 32768, 32785 },
	{ 31, 0, 1792 },
	{ 31, 4099, 59420 },
#endif
};

static void
aqrphy_dumpregs(struct aqrphy_softc *mtsc, bool full)
{
	struct mii_softc *sc = &mtsc->sc_mii;
	uint16_t reg;
	u_int i;

	/* Clause 22 */
	for (reg = 0; reg <= 0x1f; reg++)
		aqrphy_dumpreg_cl22(sc, reg);

	/* Clause 45 */
	if (full) {
		for (i = 0; i < MDIO_NMMD; i++)
			aqrphy_dumpreg_cl45_fromto(sc, i, 0, 65535);
	} else {
		for (i = 0; i < __arraycount(aqrphy_mmds); i++)
			aqrphy_dumpreg_cl45_fromto(sc,
			    aqrphy_mmds[i].daddr,
			    aqrphy_mmds[i].from,
			    aqrphy_mmds[i].to);
	}
}

void
aqrphy_reset(struct mii_softc *sc)
{

	mii_phy_reset(sc);

	aqrphy_postreset(sc);
}

/*
 * Add some code into this function if you'd like to change the default
 * behavior.
 */
void
aqrphy_postreset(struct mii_softc *sc)
{
	int rv;

	/* Clear all of the EEE advertisement bits. */
	rv = mmd_write(sc, MDIO_MMD_AN, MDIO_AN_EEEADVERT, 0);
	if (rv != 0)
		device_printf(sc->mii_dev,
		    "failed to modify MDIO_AN_EEEADVERT\n");
	rv = mmd_write(sc, MDIO_MMD_AN, MDIO_AN_EEEADVERT2, 0);
	if (rv != 0)
		device_printf(sc->mii_dev,
		    "failed to modify MDIO_AN_EEEADVERT2\n");
}
