/*	$NetBSD:$	*/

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
 * Driver for MaxLinear PHY(s).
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
#include <dev/mii/mxlphyreg.h>
#include <dev/mii/mxlphyvar.h>

static int	mxlphymatch(device_t, cfdata_t, void *);
static void	mxlphyattach(device_t, device_t, void *);
static int	mxlphy_service(struct mii_softc *, struct mii_data *, int);
static void	mxlphy_status(struct mii_softc *);
static void	mxlphy_reset(struct mii_softc *);
static void	mxlphy_postreset(struct mii_softc *);
static void	mxlphy_sysctl_create(struct mxlphy_softc *);
static int	mxlphy_sysctl_debug(SYSCTLFN_ARGS);
static int	mxlphy_dumpreg_cl22(struct mii_softc *, uint16_t);
static int	mxlphy_dumpreg_cl45_fromto(struct mii_softc *, uint16_t,
    u_int, u_int);
static void	mxlphy_dumpregs(struct mxlphy_softc *, bool);

CFATTACH_DECL_NEW(mxlphy, sizeof(struct mxlphy_softc),
    mxlphymatch, mxlphyattach, mii_phy_detach, mii_phy_activate);

static const struct mii_phy_funcs mxlphy_funcs = {
	mxlphy_service, mxlphy_status, mxlphy_reset,
};

static const struct mii_phydesc mxlphys[] = {
	MII_PHY_DESC(INTEL2, GPY211),
	MII_PHY_DESC(INTEL2, GPY211B),
	MII_PHY_DESC(INTEL2, GPY211C),
	MII_PHY_DESC(INTEL2, GPY212C),
	MII_PHY_DESC(INTEL2, GPY241B),
	MII_PHY_DESC(INTEL2, GPY241BM),
	MII_PHY_DESC(INTEL2, GPY245B),
	MII_PHY_DESC(INTEL2, GPY115B),
	MII_PHY_DESC(INTEL2, GPY115C),
	MII_PHY_DESC(INTEL2, GPY215C),
	MII_PHY_END,
};

static int
mxlphymatch(device_t parent, cfdata_t match, void *aux)
{
	struct mii_attach_args *ma = aux;

	if (mii_phy_match(ma, mxlphys) != NULL)
		return 10;

	return 0;
}

static void
mxlphyattach(device_t parent, device_t self, void *aux)
{
	struct mxlphy_softc *mxlsc = device_private(self);
	struct mii_softc *sc = &mxlsc->sc_mii;
	struct mii_attach_args *ma = aux;
	struct mii_data *mii = ma->mii_data;
	const struct mii_phydesc *mpd;
	uint16_t regval;
//	int rv;

	mpd = mii_phy_match(ma, mxlphys);
	aprint_naive(": Media interface\n");
	aprint_normal(": %s, rev. %d\n", mpd->mpd_name, MII_REV(ma->mii_id2));

	sc->mii_dev = self;
	sc->mii_inst = mii->mii_instance;
	sc->mii_phy = ma->mii_phyno;
	sc->mii_mpd_oui = MII_OUI(ma->mii_id1, ma->mii_id2);
	sc->mii_mpd_model = MII_MODEL(ma->mii_id2);
	sc->mii_mpd_rev = MII_REV(ma->mii_id2);
	sc->mii_funcs = &mxlphy_funcs;
	sc->mii_pdata = mii;
	sc->mii_flags = ma->mii_flags;

	sc->mii_flags |= MIIF_HAVE_CL45 | MIIF_INDIRECT_CL45;

	mii_lock(mii);

	mxlphy_postreset(sc);

	PHY_READ(sc, MII_BMSR, &sc->mii_capabilities);
	sc->mii_capabilities &= ma->mii_capmask;

#if 0
	/*
	 * Exclude 10base-T half duplex.
	 *
	 *  The current firmware reports 10base-T half duplex in the
	 * BMSR register. The PHY doesn't support it, so clear the bit.
	 */
	sc->mii_capabilities &= ~BMSR_10THDX;
#endif

	if (sc->mii_capabilities & BMSR_EXTSTAT)
		PHY_READ(sc, MII_EXTSR, &sc->mii_extcapabilities);

	mdio_scanphy(sc);

	/* This PHY has Clause 22 registers in MMD 0. */
	sc->mii_mdio_mmds |= __BIT(0);

	/* This PHY has neither TC nor CL22EXT registers. */
	sc->mii_mdio_mmds &= ~__BIT(MDIO_MMD_TC);
	sc->mii_mdio_mmds &= ~__BIT(MDIO_MMD_CL22EXT);

	/* The PHY's MMD[01] don't have the device present field in reg. 8. */
	sc->mii_mdio_mmds |= __BIT(MDIO_MMD_VND1) | __BIT(MDIO_MMD_VND2);

	PHY_READ(sc, MXLPHY_FWV, &regval);
	mxlsc->sc_ver_major = __SHIFTOUT(regval, FWV_MAJOR);
	mxlsc->sc_ver_minor = __SHIFTOUT(regval, FWV_MINOR);

	mii_unlock(mii);

	mdio_listmmds(sc);

	aprint_normal_dev(self, "FW version: %hd.%hd%s\n",
	    mxlsc->sc_ver_major, mxlsc->sc_ver_minor,
	    ((regval & FWV_REL) != 0) ? "" : "(test)");

#if 0
	/* LEDs */
	prop_dictionary_t prop = device_properties(self);
	uint32_t trapbits = 0;
	bool reverse_led_polarity;

	/* Get boot strap information for the LED polarity. */
	prop_dictionary_get_uint32(prop, "trapbits", &trapbits);
	aprint_debug_dev(self, "trapbits = %08x", trapbits);
	reverse_led_polarity = trapbits;
	if (reverse_led_polarity)
		aprint_debug(": reverse\n");
	else
		aprint_debug("\n");

	mii_lock(mii);

	/*
	 * W3
	 *
	 * LED0 LED1
	 * ORG  GRN
	 *
	 *    0    0    linkdown
	 *    1    0    10M or 100M
	 *    0    1    1G
	 *    1    1    2.5G
	 */

	/* LED0 */
	rv = mmd_read(sc, MDIO_MMD_VND2, MXLPHY_VND2_LED0_ON, &regval0);
	regval1 =  VNDSP2_LED_ON_2500 |VNDSP2_LED_ON_100 | VNDSP2_LED_ON_10 |
	    VNDSP2_LED_ENABLE;
	if (reverse_led_polarity == 0)
		regval1 |= VNDSP2_LED_ON_POLARITY;
	rv |= mmd_write(sc, MDIO_MMD_VND2, MXLPHY_VND2_LED0_ON, regval1);
	if (rv != 0)
		aprint_error_dev(self, "failed to access LED0_ON\n");
	else
		aprint_debug_dev(self, "LED0_ON %04hx -> %04hx\n",
		    regval0, regval1);

	/* LED0 blink */
	rv = mmd_read(sc, MDIO_MMD_VND2, MXLPHY_VND2_LED0_BLK, &regval0);
	regval1 = VNDSP2_LED_BLK_100TX | VNDSP2_LED_BLK_100RX |
	    VNDSP2_LED_BLK_10TX | VNDSP2_LED_BLK_10RX |
	    VNDSP2_LED_BLK_2500TX | VNDSP2_LED_BLK_2500RX;
	rv |= mmd_write(sc, MDIO_MMD_VND2, MXLPHY_VND2_LED0_BLK, regval1);
	if (rv != 0)
		aprint_error_dev(self, "failed to access LED0_BLK\n");
	else
		aprint_debug_dev(self, "LED0_BLK %04hx -> %04hx\n",
		    regval0, regval1);

	/* LED1 */
	rv = mmd_read(sc, MDIO_MMD_VND2, MXLPHY_VND2_LED1_ON, &regval0);
	regval1 = VNDSP2_LED_ON_2500 | VNDSP2_LED_ON_1000 | VNDSP2_LED_ENABLE;
	if (reverse_led_polarity == 0)
		regval1 |= VNDSP2_LED_ON_POLARITY;
	rv |= mmd_write(sc, MDIO_MMD_VND2, MXLPHY_VND2_LED1_ON, regval1);
	if (rv != 0)
		aprint_error_dev(self, "failed to access LED1_ON\n");
	else
		aprint_debug_dev(self, "LED1_ON %04hx -> %04hx\n",
		    regval0, regval1);

	/* LED1 blink */
	rv = mmd_read(sc, MDIO_MMD_VND2, MXLPHY_VND2_LED1_BLK, &regval0);
	regval1 = VNDSP2_LED_BLK_1000TX | VNDSP2_LED_BLK_1000RX |
	    VNDSP2_LED_BLK_2500TX | VNDSP2_LED_BLK_2500RX;
	rv |= mmd_write(sc, MDIO_MMD_VND2, MXLPHY_VND2_LED1_BLK, regval1);
	if (rv != 0)
		aprint_error_dev(self, "failed to access LED1_BLK\n");
	else
		aprint_debug_dev(self, "LED1_BLK %04hx -> %04hx\n",
		    regval0, regval1);

	/*
	 * LPI?
	 * It seems this modification is not required on PHY firmware
	 * 20240102 and newer.
	 */
	rv = mmd_read(sc, MDIO_MMD_VND1, MXLPHY_LPI_CTRL, &regval0);
	regval1 = regval0 & ~LPI_CTRL_MASK;
	rv |= mmd_write(sc, MDIO_MMD_VND1, MXLPHY_LPI_CTRL, regval1);
	if (rv != 0)
		aprint_error_dev(self, "failed to access VNDSP1 LPI_CTRL\n");
	else
		aprint_debug_dev(self, "LPI_CTRL %04hx -> %04hx\n",
		    regval0, regval1);

	mii_unlock(mii);
#endif

	mii_phy_add_media(sc);

	mii_aprint_flags(sc);

	mxlphy_sysctl_create(mxlsc);
}

static int
mxlphy_service(struct mii_softc *sc, struct mii_data *mii, int cmd)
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
mxlphy_status(struct mii_softc *sc)
{
	struct mii_data *mii = sc->mii_pdata;
	struct ifmedia_entry *ife = mii->mii_media.ifm_cur;
	uint16_t bmsr, bmcr;

	KASSERT(mii_locked(mii));

	mii->mii_media_status = IFM_AVALID;
	mii->mii_media_active = IFM_ETHER;

	PHY_READ(sc, MII_BMSR, &bmsr);
	PHY_READ(sc, MII_BMSR, &bmsr);
	if (bmsr & BMSR_LINK)
		mii->mii_media_status |= IFM_ACTIVE;

	PHY_READ(sc, MII_BMCR, &bmcr);
	if ((bmcr & BMCR_PDOWN) != 0) {
		mii->mii_media_active |= IFM_NONE;
		return;
	}

	if (bmcr & BMCR_LOOP)
		mii->mii_media_active |= IFM_LOOP;

	if (bmcr & BMCR_AUTOEN) {
		device_t dev = sc->mii_dev;
		uint16_t miistat;
		int rv;

		if ((bmsr & BMSR_ACOMP) == 0) {
			/* Erg, still trying, I guess... */
			mii->mii_media_active |= IFM_NONE;
			return;
		}

		PHY_READ(sc, MXLPHY_MIISTAT, &miistat);
		switch (__SHIFTOUT(miistat, MIISTAT_SPEED)) {
		case MIISTAT_SPEED_TEN:
			mii->mii_media_active |= IFM_10_T;
			break;
		case MIISTAT_SPEED_FAST:
			mii->mii_media_active |= IFM_100_TX;
			break;
		case MIISTAT_SPEED_GIGA:
			mii->mii_media_active |= IFM_1000_T;
			break;
		case MIISTAT_SPEED_BZ2G5:
			mii->mii_media_active |= IFM_2500_T;
			break;
		default:
			device_printf(dev,
			    "Incorrect speed (MIISTAT = %04hx)\n", miistat);
		}

		if (miistat & MIISTAT_DPX)
			mii->mii_media_active |=
			    mii_phy_flowstatus(sc) | IFM_FDX;
		else
			mii->mii_media_active |= IFM_HDX;

		if (IFM_SUBTYPE(mii->mii_media_active) == IFM_1000_T) {
			if (miistat & MIISTAT_MSRES)
				mii->mii_media_active |= IFM_ETH_MASTER;
		} else if (IFM_SUBTYPE(mii->mii_media_active) == IFM_2500_T) {
			uint16_t anst1;

			rv = mmd_read(sc, MDIO_MMD_AN,
			    MDIO_AN_MULTGT_ANSTAT, &anst1);
			if (rv == 0) {
				if (anst1 & GTSR_MS_RES) {
					mii->mii_media_active
					    |= IFM_ETH_MASTER;
					/* Diag */
					if ((miistat & MIISTAT_MSRES) == 0)
						device_printf(dev,
						    "GTSR_MS_RES is set but "
						    "MIISTAT_MSRES isn't\n");
				}
			} else
				device_printf(dev, "failed to read "
				    "AN_MULTGT_ANSTAT(%d)\n", rv);
		}
	} else
		mii->mii_media_active = ife->ifm_media;
}

void
mxlphy_reset(struct mii_softc *sc)
{

	mii_phy_reset(sc);

	mxlphy_postreset(sc);
}

/*
 * Add some code into this function if you'd like to change the default
 * behavior.
 */
void
mxlphy_postreset(struct mii_softc *sc)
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

static void
mxlphy_sysctl_create(struct mxlphy_softc *mxlsc)
{
	struct mii_softc *sc = &mxlsc->sc_mii;
	device_t dev = sc->mii_dev;
	struct sysctllog **clog = &mxlsc->sc_clog;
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
		SYSCTL_DESCR("dump debug info"), mxlphy_sysctl_debug,
		0, (void *)mxlsc, 0, CTL_CREATE, CTL_EOL) != 0)
		aprint_error_dev(dev, "could not create debug sysctl\n");
}

static int
mxlphy_sysctl_debug(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	struct mxlphy_softc *mxlsc =
	    (struct mxlphy_softc *)node.sysctl_data;
	int val = 0;
	int rv;

	node.sysctl_data = &val;
	rv = sysctl_lookup(SYSCTLFN_CALL(&node));

	if ((rv != 0) || (newp == NULL))
		return rv;
	if (val == 1)
		mxlphy_dumpregs(mxlsc, false);	/* Use table */
	else if (val == 2)
		mxlphy_dumpregs(mxlsc, true);	/* Full */

	return 0;
}

static int
mxlphy_dumpreg_cl22(struct mii_softc *sc, uint16_t reg)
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
mxlphy_dumpreg_cl45_fromto(struct mii_softc *sc, uint16_t daddr,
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
static struct mxlphy_mmds {
	uint16_t daddr;
	u_int	from;
	u_int	to;
} mxlphy_mmds[] = {
	{ 0, 0, 31 },
	{ 1, 0, 64 },
	{ 1, 16384, 16514 },
	{ 1, 32768, 32898 },
	{ 1, 49152, 49282 },
	{ 3, 0, 65 },
	{ 3, 16384, 16448 },
	{ 3, 32768, 32832 },
	{ 3, 49152, 49216 },
	{ 7, 0, 65 },
	{ 7, 16384, 16448 },
	{ 7, 32768, 32832 },
	{ 7, 49152, 49216 },
	{ 30, 0, 20 },
	{ 30, 16384, 16404 },
	{ 30, 32768, 32788 },
	{ 30, 49152, 49172 },
#if 0 /* Enable the following entries if you'd like to get very long dump. */
	{ 31, 0, 65535 },
#endif
};

static void
mxlphy_dumpregs(struct mxlphy_softc *mxlsc, bool full)
{
	struct mii_softc *sc = &mxlsc->sc_mii;
	uint16_t reg;
	u_int i;

	/* Clause 22 */
	for (reg = 0; reg <= 0x1f; reg++)
		mxlphy_dumpreg_cl22(sc, reg);

	/* Clause 45 */
	if (full) {
		for (i = 0; i < MDIO_NMMD; i++)
			mxlphy_dumpreg_cl45_fromto(sc, i, 0, 65535);
	} else {
		for (i = 0; i < __arraycount(mxlphy_mmds); i++)
			mxlphy_dumpreg_cl45_fromto(sc,
			    mxlphy_mmds[i].daddr,
			    mxlphy_mmds[i].from,
			    mxlphy_mmds[i].to);
	}
}
