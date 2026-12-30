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
 * driver for MediaTek SoC internal 2.5G PHY(s).
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD:$");

#ifdef _KERNEL_OPT
#include "opt_mii.h"
#include "opt_mt2p5gphy.h"
#endif

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/device.h>
#include <sys/socket.h>
#include <sys/errno.h>
#include <sys/sysctl.h>

#include <net/if.h>
#include <net/if_ether.h>
#include <net/if_media.h>

#include <dev/mii/mii.h>
#include <dev/mii/miivar.h>
#include <dev/mii/miidevs.h>
#include <dev/mii/mdio.h>
#include <dev/mii/mdiovar.h>

#ifdef MT2P5GPHY_DEBUG
#define MTETHPHY_DEBUG	/* Enable debug macros defined in mtethphy_debug.h */
#endif

#include <dev/mii/mt2p5gphyreg.h>
#include <dev/mii/mtethphyreg.h>
#include <dev/mii/mtethphyvar.h>
#include <dev/mii/mtethphy_debug.h>
#if 0 /* NOTYET */
#include <arm/mediatek/mt_ethvar.h>
#endif

static int	mt2p5gphymatch(device_t, cfdata_t, void *);
static void	mt2p5gphyattach(device_t, device_t, void *);
static int	mt2p5gphy_service(struct mii_softc *, struct mii_data *, int);
static void	mt2p5gphy_status(struct mii_softc *);
static void	mt2p5gphy_reset(struct mii_softc *);
static void	mt2p5gphy_postreset(struct mii_softc *);
static void	mt2p5gphy_downshift_status(struct mtethphy_softc *);
static void	mt2p5gphy_halfduplex_capability(struct mii_softc *, bool);
static void	mt2p5gphy_sysctl_create(struct mtethphy_softc *);

CFATTACH_DECL_NEW(mt2p5gphy, sizeof(struct mtethphy_softc),
    mt2p5gphymatch, mt2p5gphyattach, mii_phy_detach, mii_phy_activate);

static const struct mii_phy_funcs mt2p5gphy_funcs = {
	mt2p5gphy_service, mt2p5gphy_status, mt2p5gphy_reset,
};

static const struct mii_phydesc mt2p5gphys[] = {
	MII_PHY_DESC(xxMEDIATEK, INT2P5G),
	MII_PHY_END,
};

#ifndef MT2P5GPHY_DEBUG_FLAGS
#define MT2P5GPHY_DEBUG_FLAGS	0
#endif

/*
 * This table lists the range in which registers are likely to be present.
 * It is made imaginatively based on the results obtained by dumping
 * registers, but there is no guarantee that there are no registers outside
 * this range. Clause 45.2 "MDIO interface registers" says reserved and
 * unsupported register bits shall return a value of 0 when read.
 * It's impossible to distinguish whether a register exist or not if the
 * value is 0.
 */
static struct mtethphy_mmds mt2p5gphy_mmds[] = {
	{ 1, 0, 148 },	/* 802.3-2022 defines up to 2317 */
	{ 3, 0, 32 },	/* 802.3-2022 up to 2324 */
	{ 7, 0, 65 },	/* 802.3-2022 up to 527 */
#if 0 /* Enable the following entries if you'd like to get very long dump. */
	{ 30, 0, 1542 },
	{ 30, 32768, 32785 },
	{ 31, 0, 1346 },
#endif
};

#ifdef MT2P5GPHY_USE_HALFDUPLEX
static const bool use_half = true;
#else
static const bool use_half = false;
#endif

static int
mt2p5gphymatch(device_t parent, cfdata_t match, void *aux)
{
	struct mii_attach_args *ma = aux;

	if (mii_phy_match(ma, mt2p5gphys) != NULL)
		return 10;

	return 0;
}

static void
mt2p5gphyattach(device_t parent, device_t self, void *aux)
{
	struct mtethphy_softc *mtsc = device_private(self);
	struct mii_softc *sc = &mtsc->sc_mii;
	struct mii_attach_args *ma = aux;
	struct mii_data *mii = ma->mii_data;
	const struct mii_phydesc *mpd;
	uint16_t regval0, regval1;
	int rv;

	mpd = mii_phy_match(ma, mt2p5gphys);
	aprint_naive(": Media interface\n");
	aprint_normal(": %s, rev. %d\n", mpd->mpd_name, MII_REV(ma->mii_id2));

	sc->mii_dev = self;
	sc->mii_inst = mii->mii_instance;
	sc->mii_phy = ma->mii_phyno;
	sc->mii_mpd_oui = MII_OUI(ma->mii_id1, ma->mii_id2);
	sc->mii_mpd_model = MII_MODEL(ma->mii_id2);
	sc->mii_mpd_rev = MII_REV(ma->mii_id2);
	sc->mii_funcs = &mt2p5gphy_funcs;
	sc->mii_pdata = mii;
	sc->mii_flags = ma->mii_flags;

	sc->mii_flags |= MIIF_HAVE_CL45 | MIIF_INDIRECT_CL45;

#ifdef MT2P5GPHY_DEBUG
	/* Set debug flags. */
	mtsc->sc_debug_flags = MT2P5GPHY_DEBUG_FLAGS;
#endif

#if 0 /* NOTYET */
	/*
	 * Load firmware.
	 *
	 * The PHY is reset at the end of mt_eth_i2p5g_firmload().
	 */
	mt_eth_i2p5g_firmload(parent, self);
#endif

	mii_lock(mii);

	mt2p5gphy_halfduplex_capability(sc, use_half);

	/*
	 * mt2p5gphy_halfduplex_capability() may change the BMSR value,
	 * so set mii_capabilities here.
	 */
	PHY_READ(sc, MII_BMSR, &sc->mii_capabilities);
	sc->mii_capabilities &= ma->mii_capmask;

	if (use_half == false) {
		/*
		 * Exclude 10base-T half duplex.
		 *
		 *  The current firmware reports 10base-T half duplex in the
		 * BMSR register by default. The PHY officially doesn't
		 * support it, so clear the bit.
		 */
		sc->mii_capabilities &= ~BMSR_10THDX;
	}
#ifdef MT2P5GPHY_EXCLUDE_10MBPS
	/* For SA-W3 spec. We don't support 10Mbps. */
	sc->mii_capabilities &= ~(BMSR_10TFDX | BMSR_10THDX);
#endif

	if (sc->mii_capabilities & BMSR_EXTSTAT)
		PHY_READ(sc, MII_EXTSR, &sc->mii_extcapabilities);

	mdio_scanphy(sc);

	/* The PHY's MMD[01] don't have the device present field in reg. 8. */
	sc->mii_mdio_mmds |= __BIT(MDIO_MMD_VND1) | __BIT(MDIO_MMD_VND2);

	mdio_listmmds(sc);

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
	rv = mmd_read(sc, MDIO_MMD_VND2, MTETHPHY_VND2_LED0_ON, &regval0);
	regval1 = VND2_LED_ON_2500 | VND2_LED_ON_100 | VND2_LED_ON_10 |
	    VND2_LED_ENABLE;
	regval1 |= VND2_LED_ON_POLARITY;
	rv |= mmd_write(sc, MDIO_MMD_VND2, MTETHPHY_VND2_LED0_ON, regval1);
	if (rv != 0)
		aprint_error_dev(self, "failed to access LED0_ON\n");
	else
		DPRINT_D(mtsc, INIT, "LED0_ON %04hx -> %04hx\n",
		    regval0, regval1);

	/* LED0 blink */
	rv = mmd_read(sc, MDIO_MMD_VND2, MTETHPHY_VND2_LED0_BLK, &regval0);
	regval1 = VND2_LED_BLK_100TX | VND2_LED_BLK_100RX |
	    VND2_LED_BLK_10TX | VND2_LED_BLK_10RX |
	    VND2_LED_BLK_2500TX | VND2_LED_BLK_2500RX;
	rv |= mmd_write(sc, MDIO_MMD_VND2, MTETHPHY_VND2_LED0_BLK, regval1);
	if (rv != 0)
		aprint_error_dev(self, "failed to access LED0_BLK\n");
	else
		DPRINT_D(mtsc, INIT, "LED0_BLK %04hx -> %04hx\n",
		    regval0, regval1);

	/* LED1 */
	rv = mmd_read(sc, MDIO_MMD_VND2, MTETHPHY_VND2_LED1_ON, &regval0);
	regval1 = VND2_LED_ON_2500 | VND2_LED_ON_1000 | VND2_LED_ENABLE;
	regval1 |= VND2_LED_ON_POLARITY;
	rv |= mmd_write(sc, MDIO_MMD_VND2, MTETHPHY_VND2_LED1_ON, regval1);
	if (rv != 0)
		aprint_error_dev(self, "failed to access LED1_ON\n");
	else
		DPRINT_D(mtsc, INIT, "LED1_ON %04hx -> %04hx\n",
		    regval0, regval1);

	/* LED1 blink */
	rv = mmd_read(sc, MDIO_MMD_VND2, MTETHPHY_VND2_LED1_BLK, &regval0);
	regval1 = VND2_LED_BLK_1000TX | VND2_LED_BLK_1000RX |
	    VND2_LED_BLK_2500TX | VND2_LED_BLK_2500RX;
	rv |= mmd_write(sc, MDIO_MMD_VND2, MTETHPHY_VND2_LED1_BLK, regval1);
	if (rv != 0)
		aprint_error_dev(self, "failed to access LED1_BLK\n");
	else
		DPRINT_D(mtsc, INIT, "LED1_BLK %04hx -> %04hx\n",
		    regval0, regval1);

	/*
	 * LPI?
	 * It seems this modification is not required on PHY firmware
	 * 20240102 and newer.
	 */
	rv = MTEP_MMD_CLRBITS(sc, MDIO_MMD_VND1, MT2P5GPHY_VND1_LPI_CTRL,
	    VND1_LPI_CTRL_MASK);
	if (rv != 0)
		aprint_error_dev(self, "failed to access VND1_LPI_CTRL\n");

	/*
	 * Use next page.
	 * It seems this modification is not required on PHY firmware
	 * 20240102 and newer.
	 */
	uint32_t val32_0, val32_1;
	rv = PHY_WRITE(sc, MTETHPHY_PAGESEL, MTETHPHY_DEBUG_PAGE);
	rv |= mtethphy_tkr_read_paged(sc, DEBUG_IO_CHAN_ZERO,
	    DEBUG_IO_NODE_PMA, 0x3c, &val32_0);
	val32_1 = val32_0 | __BIT(6); /* from Linux */
	rv |= mtethphy_tkr_write_paged(sc, DEBUG_IO_CHAN_ZERO,
	    DEBUG_IO_NODE_PMA,
	    0x3c, val32_1);
	rv |= PHY_WRITE(sc, MTETHPHY_PAGESEL, 0);
	if (rv != 0)
		aprint_error_dev(self, "failed to modify next page bit\n");
	else
		DPRINT_D(mtsc, INIT, "DEBUG 0x3c %04hx -> %04hx\n",
		    val32_0, val32_1);

	/* Downshift. */
	rv = PHY_WRITE(sc, MTETHPHY_PAGESEL, MTETHPHY_EXTEND_1_PAGE);
	rv |= PHY_READ(sc, MTETHPHY_AUX_CSR_P1, &regval0);
	rv |= PHY_WRITE(sc, MTETHPHY_PAGESEL, 0);
	if (rv == 0) {
		mtsc->sc_dshift_traincycle =
		    __SHIFTOUT(regval0, AUX_CSR_P1_DSHIFT_TRAINCYCLE_2P5GPHY);
		DPRINT_D(mtsc, INIT,
		    "AUX_CSR_P1 %04hx, DSHIFT_TRAINCYCLE=%u\n", regval0,
		    mtsc->sc_dshift_traincycle);
	} else {
		mtsc->sc_dshift_traincycle = 3;
		aprint_error_dev(self, "failed to access AUX_CSR_P1\n");
	}
	mtsc->sc_downshift = true;
	mtethphy_downshift_control(mtsc);

	/* Auto MDI/MDI-X. */
	mtsc->sc_hw_mdi_control = MDIMDIX_MODE_AUTO;

	/* Set the default values. */
	mt2p5gphy_postreset(sc);

	mii_unlock(mii);

	mii_phy_add_media(sc);

	/*
	 * Calculate the max wait time for autonegotiation with downshift.
	 * This chip doesn't go down to 10Mbps.
	 * 2.5Gbps -> 1Gbps -> 100Mbps.
	 */
	u_int trainadd;

	/* The max time with downshift(1 training cycle each). */
	sc->mii_anegticks = MII_ANEGTICKS_2P5GE + MII_ANEGTICKS_GIGE +
	    MII_ANEGTICKS;

	/* Calculate additional time based on sc_dshift_traincycle. */
	KASSERT(mtsc->sc_dshift_traincycle >= 1);
	trainadd = (ETHER_LINK_FAIL_INHIBIT_TIMER_MAX_MULTGT +
	    ETHER_LINK_FAIL_INHIBIT_TIMER_MAX_1G) *
	    (mtsc->sc_dshift_traincycle - 1);
	DPRINT_D(mtsc, INIT, "extra train time: %u ms\n", trainadd);
	trainadd = roundup(trainadd, 1000) / 1000;
	DPRINT_D(mtsc, INIT, "extra train time: %u s\n", trainadd);
	sc->mii_anegticks += trainadd;
	aprint_normal_dev(self, "anegticks: %u\n", sc->mii_anegticks);

	mii_aprint_flags(sc);

	/* Sysctl related. */
	mtsc->sc_mmdtbl = &mt2p5gphy_mmds[0];
	mtsc->sc_mmdtbl_nent = __arraycount(mt2p5gphy_mmds);
	mt2p5gphy_sysctl_create(mtsc);
}

static int
mt2p5gphy_service(struct mii_softc *sc, struct mii_data *mii, int cmd)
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

		/*
		 * Workaround for 2.5G -> 100M transition problem.
		 * With some link partners, changing the speed from 2.5G to
		 * 100M while the link is up may result in a link flap or
		 * a failure to re-establish the link. To workaround this
		 * issue, set BMCR_PDOWN and then immediately clear it,
		 * forcing a temporary link down state and ensuring reliable
		 * link renegotiation.
		 */
		if ((IFM_SUBTYPE(sc->mii_media_active) == IFM_2500_T) &&
		    (IFM_SUBTYPE(ife->ifm_media) == IFM_100_TX)) {
			PHY_READ(sc, MII_BMCR, &reg);
			reg |= BMCR_PDOWN;
			PHY_WRITE(sc, MII_BMCR, reg);
			reg &= ~BMCR_PDOWN;
			PHY_WRITE(sc, MII_BMCR, reg);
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
mt2p5gphy_status(struct mii_softc *sc)
{
	struct mtethphy_softc *mtsc = (struct mtethphy_softc *)sc;
	struct mii_data *mii = sc->mii_pdata;
	struct ifmedia_entry *ife = mii->mii_media.ifm_cur;
	device_t dev = sc->mii_dev;
	uint16_t bmsr, bmcr, lstat;
	u_int mdi_status;
	int rv;

	KASSERT(mii_locked(mii));

	mii->mii_media_status = IFM_AVALID;
	mii->mii_media_active = IFM_ETHER;

	/* Default to unknown. */
	mdi_status = ETHER_MDI_STAT_UNKNOWN;

	PHY_READ(sc, MII_BMSR, &bmsr);
	PHY_READ(sc, MII_BMSR, &bmsr);
	if (bmsr & BMSR_LINK)
		mii->mii_media_status |= IFM_ACTIVE;

	PHY_READ(sc, MII_BMCR, &bmcr);
	if ((bmcr & BMCR_PDOWN) != 0) {
		mii->mii_media_active |= IFM_NONE;
		goto update_mdi_status;
	}

	if (bmcr & BMCR_LOOP)
		mii->mii_media_active |= IFM_LOOP;

	if (bmcr & BMCR_AUTOEN) {
		uint16_t auxcsr;

		if ((bmsr & BMSR_ACOMP) == 0) {
			/* Erg, still trying, I guess... */
			mii->mii_media_active |= IFM_NONE;
			goto update_mdi_status;
		}

		PHY_READ(sc, MTETHPHY_AUX_CSR, &auxcsr);
		switch (__SHIFTOUT(auxcsr, AUX_CSR_SPEED_2P5GPHY)) {
		case AUX_CSR_SPEED_10M:
			mii->mii_media_active |= IFM_10_T;
			break;
		case AUX_CSR_SPEED_100M:
			mii->mii_media_active |= IFM_100_TX;
			break;
		case AUX_CSR_SPEED_1G:
			mii->mii_media_active |= IFM_1000_T;
			break;
		case AUX_CSR_SPEED_2P5G:
			mii->mii_media_active |= IFM_2500_T;
			break;
		default:
			device_printf(dev,
			    "Unknown speed (AUX_CSR=%04hx, speed=%04hx)\n",
			    auxcsr,
			    (uint16_t)__SHIFTOUT(auxcsr,
				AUX_CSR_SPEED_2P5GPHY));
		}
		rv = mmd_read(sc, MDIO_MMD_VND1, MTETHPHY_VND1_LSTAT, &lstat);
		if (rv == 0) {
			if (lstat & VND1_LSTAT_FDX)
				mii->mii_media_active |=
				    mii_phy_flowstatus(sc) | IFM_FDX;
			else
				mii->mii_media_active |= IFM_HDX;

			/*
			 * The MDIO_PMAPMD_MULTGT_PASWPOLAR register can be
			 * used only if the link is up as 2.5GBASE-T.
			 * We have the vendor specific register for all
			 * speeds, so use it.
			 */
			mdi_status = MTETHPHY_LSTAT_2_ETHER_MDI_STAT(lstat);
			DPRINT_D(mtsc, STAT, "VND1_LSTAT=%04hx %s\n", lstat,
			    (lstat & VND1_LSTAT_MDIX) ? "MDI-X" : "MDI");
		} else
			device_printf(dev,
			    "failed to read VND1_LSTAT(%d)\n", rv);

		/*
		 * PHY firmware rate adaptation workaround.
		 * The PHY may generate pause frames to the MAC when it's busy,
		 * so indicate that the MAC should always enable RX pause
		 * function.
		 */
		mii->mii_media_active |= IFM_FLOW | IFM_ETH_RXPAUSE;

		if (IFM_SUBTYPE(mii->mii_media_active) == IFM_1000_T) {
			uint16_t gtsr;

			PHY_READ(sc, MII_GTSR, &gtsr);
			if (gtsr & GTSR_MS_RES)
				mii->mii_media_active |= IFM_ETH_MASTER;
		} else if (IFM_SUBTYPE(mii->mii_media_active) == IFM_2500_T) {
			uint16_t anst1;

			rv = mmd_read(sc, MDIO_MMD_AN,
			    MDIO_AN_MULTGT_ANSTAT, &anst1);
			if (rv == 0) {
				if (anst1 & GTSR_MS_RES)
					mii->mii_media_active
					    |= IFM_ETH_MASTER;
			} else
				device_printf(dev, "failed to read "
				    "AN_MULTGT_ANSTAT(%d)\n", rv);
		}

		mt2p5gphy_downshift_status(mtsc);
	} else {
		mii->mii_media_active = ife->ifm_media;
		if ((mii->mii_media_status & IFM_ACTIVE) != 0) {
			rv = mmd_read(sc, MDIO_MMD_VND1,
			    MTETHPHY_VND1_LSTAT, &lstat);
			if (rv == 0) {
				mdi_status =
				    MTETHPHY_LSTAT_2_ETHER_MDI_STAT(lstat);
				DPRINT_D(mtsc, STAT, "VND1_LSTAT=%04hx %s\n",
				    lstat, (lstat & VND1_LSTAT_MDIX) ?
				    "MDI-X" : "MDI");
			} else
				device_printf(dev, "failed to read "
				    "VND1_LSTAT(%d)\n", rv);
		}

		/* PHY firmware rate adaptation workaround. See above. */
		mii->mii_media_active |= IFM_FLOW | IFM_ETH_RXPAUSE;
	}

update_mdi_status:
	/* It's referenced in mtethphy_sysctl_mdi_status(). */
	atomic_store_relaxed(&mtsc->sc_eth_mdi_status, mdi_status);
}

void
mt2p5gphy_reset(struct mii_softc *sc)
{
#ifdef MT2P5GPHY_DEBUG
	struct mtethphy_softc *mtsc = (struct mtethphy_softc *)sc;
#endif

	DPRINT_DF(mtsc, INIT, "called\n");
	mii_phy_reset(sc);

	mt2p5gphy_postreset(sc);
}

/*
 * Add some code into this function if you'd like to change the default
 * behavior.
 */
void
mt2p5gphy_postreset(struct mii_softc *sc)
{
	struct mtethphy_softc *mtsc = (struct mtethphy_softc *)sc;
	int rv;

	DPRINT_DF(mtsc, INIT, "called\n");

	/*
	 * Auto MDI/MDI-X.
	 * The register is cleared on reset.
	 */
	mtethphy_mdi_control(mtsc);

	/*
	 * Downshift.
	 * The register is cleared on reset.
	 */
	mtethphy_downshift_control(mtsc);

	/*
	 * Clear all of the EEE advertisement bits, just to be sure;
	 * the default values of them seem all-0.
	 * If EEE is enabled, the values in this function need to be
	 * reinitialized.
	 */
	rv = mmd_write(sc, MDIO_MMD_AN, MDIO_AN_EEEADVERT, 0);
	if (rv != 0)
		device_printf(sc->mii_dev,
		    "failed to modify MDIO_AN_EEEADVERT\n");
	rv = mmd_write(sc, MDIO_MMD_AN, MDIO_AN_EEEADVERT2, 0);
	if (rv != 0)
		device_printf(sc->mii_dev,
		    "failed to modify MDIO_AN_EEEADVERT2\n");

	mt2p5gphy_halfduplex_capability(sc, use_half);
}

static void
mt2p5gphy_halfduplex_capability(struct mii_softc *sc, bool enable)
{
#ifdef MT2P5GPHY_DEBUG
	struct mtethphy_softc *mtsc = (struct mtethphy_softc *)sc;
#endif
	uint16_t reg;
	int rv;

	/* Control parallel detection. */
	rv = mmd_read(sc, MDIO_MMD_VND1, MT2P5GPHY_VND1_PMAPMD_SPDABLTY, &reg);
	if (rv != 0)
		device_printf(sc->mii_dev,
		    "failed to read VND1_PMAPMD_SPDABLTY\n");
	DPRINT_D(mtsc, INIT, "VND1_PMAPMD_SPDABLTY %04hx", reg);
	reg &= ~(VND1_SPDABLTY_100TX_HDX | VND1_SPDABLTY_10T_HDX);
	if (enable) {
#ifndef MT2P5GPHY_EXCLUDE_10MBPS
		reg |= VND1_SPDABLTY_10T_HDX;
#endif
		reg |= VND1_SPDABLTY_100TX_HDX;
	}
	rv = mmd_write(sc, MDIO_MMD_VND1, MT2P5GPHY_VND1_PMAPMD_SPDABLTY, reg);
	if (rv != 0)
		device_printf(sc->mii_dev,
		    "failed to write VND1_PMAPMD_SPDABLTY\n");
	DPRINT(mtsc, INIT, "-> %04hx\n", reg);
}

/* Set downshift status into mii->mii_media_active. */
void
mt2p5gphy_downshift_status(struct mtethphy_softc *mtsc)
{
	struct mii_softc *sc = &mtsc->sc_mii;
#if 0 /* NOTYET */
	struct mii_data *mii = sc->mii_pdata;
#endif
	device_t dev = sc->mii_dev;
	uint16_t dshift;
	int rv;

	rv = PHY_WRITE(sc, MTETHPHY_PAGESEL, MTETHPHY_EXTEND_1_PAGE);
	if (rv != 0) {
		device_printf(dev,
		    "failed to select EXTEND_1_PAGE(rv=%d)\n", rv);
		return;
	}

	rv = PHY_READ(sc, MT2P5GPHY_DOWNSHIFT_STAT, &dshift);
	if (rv != 0) {
		device_printf(dev,
		    "failed to read DOWNSHIFT_STAT(rv=%d)\n", rv);
		return;
	}
#if 0 /* NOTYET */
	if ((dshift & (DOWNSHIFT_STAT_DOWNTO1G | DOWNSHIFT_STAT_DOWNTO100M))
	    != 0)
		mii->mii_media_active |= IFM_ETH_DOWNSHIFT;
#endif

	rv = PHY_WRITE(sc, MTETHPHY_PAGESEL, 0);
	if (rv != 0) {
		device_printf(dev,
		    "failed to back to page 0(rv=%d)\n", rv);
		return;
	}
	DPRINT_D(mtsc, STAT, "DOWNSHIFT_STAT=%04hx\n", dshift);
}

static void
mt2p5gphy_sysctl_create(struct mtethphy_softc *mtsc)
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
		CTLTYPE_BOOL, "downshift_enable",
		SYSCTL_DESCR("control downshift"),
		mtethphy_sysctl_downshift,
		0, (void *)mtsc, 0, CTL_CREATE, CTL_EOL) != 0)
		aprint_error_dev(dev, "could not create downshift sysctl\n");
	if (sysctl_createv(clog, 0, &rnode, &cnode, CTLFLAG_READWRITE,
		CTLTYPE_INT, "mdi_control",
		SYSCTL_DESCR("control MDI polarity:\n"
		    "\t0 Auto MDI/MDIX\n"
		    "\t1 Fixed to MDI\n"
		    "\t2 Fixed to MDIX"),
		mtethphy_sysctl_mdi_control,
		0, (void *)mtsc, 0, CTL_CREATE, CTL_EOL) != 0)
		aprint_error_dev(dev, "could not create MDI sysctl\n");
	if (sysctl_createv(clog, 0, &rnode, &cnode, CTLFLAG_READONLY,
		CTLTYPE_INT, "mdi_status",
		SYSCTL_DESCR("MDI polarity status:\n"
		    "\t0 Unknown\n"
		    "\t1 Normal\n"
		    "\t2 Crossover"),
		mtethphy_sysctl_mdi_status,
		0, (void *)mtsc, 0, CTL_CREATE, CTL_EOL) != 0)
		aprint_error_dev(dev, "could not create MDI sysctl\n");
#ifdef MT2P5GPHY_DEBUG
	if (sysctl_createv(clog, 0, &rnode, &cnode, CTLFLAG_READWRITE,
		CTLTYPE_INT, "reset",
		SYSCTL_DESCR("call PHY_RESET()"),
		mtethphy_sysctl_reset,
		0, (void *)mtsc, 0, CTL_CREATE, CTL_EOL) != 0)
		aprint_error_dev(dev, "could not create reset sysctl\n");
	if (sysctl_createv(clog, 0, &rnode, &cnode, CTLFLAG_READWRITE,
		CTLTYPE_INT, "debug_flags",
		SYSCTL_DESCR("control debug flag"),
		mtethphy_sysctl_debug_flags,
		0, (void *)mtsc, 0, CTL_CREATE, CTL_EOL) != 0)
		aprint_error_dev(dev, "could not create debug flag sysctl\n");
	if (sysctl_createv(clog, 0, &rnode, &cnode, CTLFLAG_READWRITE,
		CTLTYPE_INT, "debug_dump",
		SYSCTL_DESCR("dump debug info"), mtethphy_sysctl_debug,
		0, (void *)mtsc, 0, CTL_CREATE, CTL_EOL) != 0)
		aprint_error_dev(dev, "could not create debug sysctl\n");
#endif
}
