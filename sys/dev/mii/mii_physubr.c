/*	$NetBSD: mii_physubr.c,v 1.104 2026/12/14 15:41:00 msaitoh Exp $	*/

/*-
 * Copyright (c) 1998, 1999, 2000, 2001 The NetBSD Foundation, Inc.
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

/*
 * Subroutines common to all PHYs.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: mii_physubr.c,v 1.104 2026/12/14 15:41:00 msaitoh Exp $");

#ifdef _KERNEL_OPT
#include "opt_mii.h"
#endif

#include <sys/param.h>
#include <sys/device.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/socket.h>
#include <sys/errno.h>
#include <sys/module.h>
#include <sys/module_hook.h>
#include <sys/proc.h>

#include <net/if.h>
#include <net/if_media.h>
#include <net/route.h>

#include <dev/dev_verbose.h>

#include <dev/mii/mii.h>
#include <dev/mii/miidevs.h>
#include <dev/mii/miivar.h>
#include <dev/mii/mdio.h>

#ifdef MII_PHYSUBR_DEBUG
/*
 * DPRINT*() macros.
 * _F:     Prepend the function name.
 * _D:     Prepend device name using with device_printf().
 */
#define DPRINT(fmt, args...)		printf(fmt, ##args)
#define DPRINT_F(fmt, args...)		printf("%s: " fmt, __func__, ##args)
#define DPRINT_D(dev, fmt, args...)	device_printf((dev), fmt, ##args)
#define DPRINT_DF(dev, fmt, args...)	device_printf((dev), "%s: " fmt,    \
	    __func__, ##args)
#else
#define DPRINT(fmt, args...)		__nothing
#define DPRINT_F(fmt, args...)		__nothing
#define DPRINT_D(dev, fmt, args...)	__nothing
#define DPRINT_DF(dev, fmt, args...)	__nothing
#endif /* MII_PHYSUBR_DEBUG */

DEV_VERBOSE_DEFINE(mii);

static int	mii_phy_auto_cl45(struct mii_softc *);
static void	mii_phy_auto_timeout_locked(struct mii_softc *);
static void	mii_phy_auto_timeout(void *);
static void	mii_phy_statusmsg(struct mii_softc *);

const char *
mii_get_descr(char *descr, size_t len, uint32_t oui, uint32_t model)
{
	char temp[MII_MAX_DESCR_LEN];

	mii_load_verbose();
	if (miiverbose_loaded) {
		if (mii_findvendor(temp, sizeof(temp), oui) == NULL) {
			descr[0] = '\0';
			return NULL;
		}
		strlcpy(descr, temp, len);
		strlcat(descr, " ", len);
		if (mii_findproduct(temp, sizeof(temp), oui, model) == NULL) {
			descr[0] = '\0';
			return NULL;
		}
		strlcat(descr, temp, len);
		return descr;
	}
	snprintf(descr, len, "OUI 0x%06x model 0x%04x", oui, model);
	return NULL;
}

/*
 * Media to register setting conversion table.  Order matters.
 */
static const struct mii_media mii_media_table[MII_NMEDIA] = {
	/* None */
	{ BMCR_ISO,		ANAR_CSMA,
	  0, },

	/* 10baseT */
	{ BMCR_S10,		ANAR_CSMA | ANAR_10,
	  0, },

	/* 10baseT-FDX */
	{ BMCR_S10|BMCR_FDX,	ANAR_CSMA | ANAR_10_FD,
	  0, },

	/* 100baseT4 */
	{ BMCR_S100,		ANAR_CSMA | ANAR_T4,
	  0, },

	/* 100baseTX */
	{ BMCR_S100,		ANAR_CSMA | ANAR_TX,
	  0, },

	/* 100baseTX-FDX */
	{ BMCR_S100|BMCR_FDX,	ANAR_CSMA | ANAR_TX_FD,
	  0, },

	/* 1000baseX */
	{ BMCR_S1000,		ANAR_CSMA,
	  0, },

	/* 1000baseX-FDX */
	{ BMCR_S1000|BMCR_FDX,	ANAR_CSMA,
	  0, },

	/* 1000baseT */
	{ BMCR_S1000,		ANAR_CSMA,
	  GTCR_ADV_1000THDX },

	/* 1000baseT-FDX */
	{ BMCR_S1000,		ANAR_CSMA,
	  GTCR_ADV_1000TFDX },

	/* 2500baseT-FDX */
	{ 0,			ANAR_CSMA | ANAR_XNP,
	  0 },
};

void
mii_phy_setmedia(struct mii_softc *sc)
{
	struct mii_data *mii = sc->mii_pdata;
	struct ifmedia_entry *ife = mii->mii_media.ifm_cur;
#ifdef MII_PHYSUBR_DEBUG
	device_t dev = sc->mii_dev;
#endif
	u_int subtype;
	uint16_t bmcr, anar, gtcr;

	KASSERT(mii_locked(mii));

	subtype = IFM_SUBTYPE(ife->ifm_media);
	if ((subtype == IFM_AUTO) || (subtype == IFM_1000_T) ||
	    (subtype == IFM_2500_T)) {
		(void) mii_phy_auto(sc);
		return;
	}

	/* Table index is stored in the media entry. */

#ifdef DIAGNOSTIC
	if (/* ife->ifm_data < 0 || */ ife->ifm_data >= MII_NMEDIA)
		panic("mii_phy_setmedia");
#endif

	anar = mii_media_table[ife->ifm_data].mm_anar;
	bmcr = mii_media_table[ife->ifm_data].mm_bmcr;
	gtcr = mii_media_table[ife->ifm_data].mm_gtcr;

	if (mii->mii_media.ifm_media & IFM_ETH_MASTER) {
		switch (subtype) {
		case IFM_1000_T:
			gtcr |= GTCR_MAN_MS | GTCR_ADV_MS;
			break;

		default:
			panic("mii_phy_setmedia: MASTER on wrong media");
		}
	}

	if (mii->mii_media.ifm_media & IFM_FLOW) {
		if (sc->mii_flags & MIIF_IS_1000X)
			anar |= ANAR_X_PAUSE_SYM | ANAR_X_PAUSE_ASYM;
		else {
			anar |= ANAR_FC;
			/* XXX Only 1000BASE-T has PAUSE_ASYM? */
			if ((sc->mii_flags & MIIF_HAVE_GTCR) &&
			    (sc->mii_extcapabilities &
			     (EXTSR_1000THDX | EXTSR_1000TFDX)))
				anar |= ANAR_PAUSE_ASYM;
		}
	}

	if (ife->ifm_media & IFM_LOOP)
		bmcr |= BMCR_LOOP;

	PHY_WRITE(sc, MII_ANAR, anar);
	DPRINT_DF(dev, "ANAR -> %04hx\n", anar);
	if (sc->mii_flags & MIIF_HAVE_GTCR) {
		PHY_WRITE(sc, MII_100T2CR, gtcr);
		DPRINT_DF(dev, "GTCR -> %04hx\n", gtcr);
	}
	PHY_WRITE(sc, MII_BMCR, bmcr);
	DPRINT_DF(dev, "BMCR -> %04hx\n", bmcr);
}

/*
 * Execute autonegotiation using with clause 45 registers.
 * Some configurations related to 10/100/1000 speeds are handled in
 * mii_phy_auto() although almost all of them can also be controlled via
 * clause 45 registers.
 */
static int
mii_phy_auto_cl45(struct mii_softc *sc)
{
	struct mii_data *mii = sc->mii_pdata;
	struct ifmedia_entry *ife = mii->mii_media.ifm_cur;
	device_t dev = sc->mii_dev;
	uint16_t extablty, mgtan = 0, anctrl, anar1;
	uint16_t ena = 0;
	bool ablty_only10g = false;
	int rv = 0;

	/*
	 * 0) Get the speed ability from the PMA/PMD register and use it to
	 * determine the advertise bits. Set all hardware-supported
	 * advertisement bits into "ena". The fast retrain capability is
	 * enabled by default.
	 */
	rv = mmd_read(sc, MDIO_MMD_PMAPMD, MDIO_PMAPMD_EXTABLTY, &extablty);
	if (rv != 0) {
		device_printf(dev,
		    "failed to read MDIO_PMAPMD_EXTABLTY(rv = %d)\n", rv);
		return rv;
	}
	DPRINT_DF(dev, "PMAPMD extablty = %04hx\n", extablty);
	if (extablty & PMAPMD_EXTABLTY_2P5G_5G) {
		uint16_t ablty2;

		rv = mmd_read(sc, MDIO_MMD_PMAPMD,
		    MDIO_PMAPMD_EXTABLTY_2P5G5G, &ablty2);
		if (rv != 0) {
			device_printf(dev,
			    "failed to read MDIO_PMAPMD_EXTABLTY_2P5G5G"
			    "(rv = %d)\n", rv);
			return rv;
		}
		DPRINT_DF(dev, "2p5g5gablty = %04hx\n", ablty2);
		if (ablty2 & PMAPMD_EXTABLTY_2P5G5G_2P5G_T)
			ena |= AN_MULTGT_ANCTRL_ABILITIES_2P5G_T;
		if (ablty2 & PMAPMD_EXTABLTY_2P5G5G_5G_T)
			ena |= AN_MULTGT_ANCTRL_ABILITIES_5G_T;
	}
	if (extablty & PMAPMD_EXTABLTY_10G_T)
		ena |= AN_MULTGT_ANCTRL_ABILITIES_10G_T;
	if ((extablty & PMAPMD_EXTABLTY_25G) != 0) {
		uint16_t exa25g;

		rv = mmd_read(sc, MDIO_MMD_PMAPMD, MDIO_PMAPMD_EXTABLTY_25G,
		    &exa25g);
		if (rv != 0) {
			device_printf(dev,
			    "failed to access PMAPMD_EXTABLTY_25G\n");
		}
		if (exa25g & PMAPMD_EXTABLTY_25G_T)
			ena |= AN_MULTGT_ANCTRL_ABILITIES_25G_T;
	}
	if (extablty & PMAPMD_EXTABLTY_40G_100G) {
		uint16_t ablty_40;

		rv = mmd_read(sc, MDIO_MMD_PMAPMD,
		    MDIO_PMAPMD_EXTABLTY_40G100G, &ablty_40);
		if (rv != 0) {
			device_printf(dev,
			    "failed to read MDIO_PMAPMD_EXTABLTY_40G100G"
			    "(rv = %d)\n", rv);
			return rv;
		}
		DPRINT_DF(dev, "40G100Gablty = %04hx\n", ablty_40);
		if (ablty_40 & PMAPMD_EXTABLTY_40G100G_40G_T)
			ena |= AN_MULTGT_ANCTRL_ABILITIES_40G_T;
	}
	if (ena == AN_MULTGT_ANCTRL_ABILITIES_10G_T) {
		/*
		 * 10GBASE-T only device! The following flag is used to
		 * control the loop timing capability.
		 */
		ablty_only10g = true;
	}

	/*
	 * 1) Modify advertise bits corresponding to the requested media
	 * type.
	 */
	DPRINT_DF(dev, "ena      = %04hx", ena);
	switch (IFM_SUBTYPE(ife->ifm_media)) {
	case IFM_AUTO:
		/* Advertise all abilities. */
		break;
	case IFM_40G_T:
		ena &= AN_MULTGT_ANCTRL_ABILITIES_40G_T;
		break;
	case IFM_25G_T:
		ena &= AN_MULTGT_ANCTRL_ABILITIES_25G_T;
		break;
	case IFM_10G_T:
		ena &= AN_MULTGT_ANCTRL_ABILITIES_10G_T;
		break;
	case IFM_5000_T:
		ena &= AN_MULTGT_ANCTRL_ABILITIES_5G_T;
		break;
	case IFM_2500_T:
		ena &= AN_MULTGT_ANCTRL_ABILITIES_2P5G_T;
		break;
	default:
		ena &= ~AN_MULTGT_ANCTRL_ABILITIES_SPEED;
		break;
	}
	DPRINT(" -> %04hx\n", ena);

	/* 2) Set MDIO_AN_MULTGT_ANCTRL. */
	rv = mmd_read(sc, MDIO_MMD_AN, MDIO_AN_MULTGT_ANCTRL, &mgtan);
	if (rv != 0) {
		device_printf(dev,
		    "failed to read MDIO_AN_MULTGT_ANCTRL(rv = %d)\n", rv);
		return rv;
	}
	DPRINT_DF(dev, "mmd %d reg %d mgtan = %04hx",
	    MDIO_MMD_AN, MDIO_AN_MULTGT_ANCTRL, mgtan);
	mgtan &= ~AN_MULTGT_ANCTRL_ABILITIES_SPEED;
	mgtan |= ena;
	/*
	 * On 10GBASE-T, the loop timing is optional. The function is mandatory
	 * for 2.5G, 5G and 40G. See table 126.16 "2.5GBASE-T and 5GBASE-T
	 * Base and Next Page bit assignments" in IEEE 802.3-2022 126.6.1.2
	 * "2.5GBBASE-T and 5GBASE-T Auto-Negotiation page use".
	 *
	 * We can't know if the loop timing function is implemented on the
	 * 10GBASE-T only device (IEEE 802.3-2022 55.1.2.2
	 * "Major capabilities/options"). Don't modify the capability bit on
	 * such devices to use the default value.
	 */
	if (!ablty_only10g)
		mgtan |= AN_MULTGT_ANCTRL_10G_T_LT;
	DPRINT(" -> %04hx (rv = %d)\n", mgtan, rv);
	rv = mmd_write(sc, MDIO_MMD_AN, MDIO_AN_MULTGT_ANCTRL, mgtan);
	if (rv != 0) {
		device_printf(dev,
		    "failed to write MDIO_AN_MULTGT_ANCTRL(rv = %d)\n", rv);
		return rv;
	}

	/*
	 * 3) Set MDIO_AN_ADVERT1.
	 * If the clause 22's ANAR register exists, MDIO_AN_ADVERT1 is
	 * the copy of the ANAR. It's already set in mii_phy_auto().
	 */
	rv = mmd_read(sc, MDIO_MMD_AN, MDIO_AN_ADVERT1, &anar1);
	if (rv != 0) {
		device_printf(dev,
		    "failed to read MDIO_AN_ADVERT1(rv = %d)\n", rv);
		return rv;
	}
	DPRINT_DF(dev, "mmd %d reg %d anar1 = %04x",
	    MDIO_MMD_AN, MDIO_AN_ADVERT1, anar1);
	if ((sc->mii_flags & MIIF_DOPAUSE) != 0) {
		/*
		 * The location of pause bits for 1000BASE-X is different
		 * from others, but clause 45 doesn't support 1000BASE-X.
		 */
		anar1 |= ANAR_PAUSE_TOWARDS;
	}

	anar1 |= ANAR_XNP; /* Set to send capabilityes in the XNP message. */
	DPRINT(" -> %04hx (rv = %d)\n", anar1, rv);
	rv = mmd_write(sc, MDIO_MMD_AN, MDIO_AN_ADVERT1, anar1);
	if (rv != 0) {
		device_printf(dev,
		    "failed to write MDIO_AN_ADVERT1(rv = %d)\n", rv);
		return rv;
	}

	/* 4) Do autonegotiation. */
	rv = mmd_read(sc, MDIO_MMD_AN, MDIO_AN_CTRL1, &anctrl);
	if (rv != 0) {
		device_printf(dev, "failed to read MDIO_AN_CTRL1(rv = %d)\n",
			rv);
		return rv;
	}
	DPRINT_DF(dev, "anctrl = %04hx", anctrl);
	anctrl |= AN_CTRL1_AUTOEN | AN_CTRL1_STARTNEG;
	DPRINT(" -> %04hx (rv = %d)\n", anctrl, rv);
	rv = mmd_write(sc, MDIO_MMD_AN, MDIO_AN_CTRL1, anctrl);
	if (rv != 0) {
		device_printf(dev, "failed to write MDIO_AN_CTRL1(rv = %d)\n",
			rv);
		return rv;
	}

	return rv;
}

/* Setup autonegotiation and start it. */
int
mii_phy_auto(struct mii_softc *sc)
{
	struct mii_data *mii = sc->mii_pdata;
	struct ifmedia_entry *ife = mii->mii_media.ifm_cur;
	device_t dev = sc->mii_dev;

	KASSERT(mii_locked(mii));

	sc->mii_ticks = 0;
	if ((sc->mii_flags & MIIF_DOINGAUTO) == 0) {
		/*
		 * Check for 1000BASE-X.  Autonegotiation is a bit
		 * different on such devices.
		 */
		if (sc->mii_flags & MIIF_IS_1000X) {
			uint16_t anar = 0;

			if (sc->mii_extcapabilities & EXTSR_1000XFDX)
				anar |= ANAR_X_FD;
			if (sc->mii_extcapabilities & EXTSR_1000XHDX)
				anar |= ANAR_X_HD;

			if (sc->mii_flags & MIIF_DOPAUSE) {
				/* XXX Asymmetric vs. symmetric? */
				anar |= ANLPAR_X_PAUSE_TOWARDS;
			}

			PHY_WRITE(sc, MII_ANAR, anar);
		} else {
			u_int subtype = IFM_SUBTYPE(ife->ifm_media);
			uint16_t anar;

			anar = BMSR_MEDIA_TO_ANAR(sc->mii_capabilities) |
			    ANAR_CSMA;
			if (sc->mii_flags & MIIF_DOPAUSE) {
				anar |= ANAR_FC;
				/* XXX Only 1000BASE-T has PAUSE_ASYM? */
				if ((sc->mii_flags & MIIF_HAVE_GTCR) &&
				    (sc->mii_extcapabilities &
				     (EXTSR_1000THDX | EXTSR_1000TFDX)))
					anar |= ANAR_PAUSE_ASYM;
			}

			/*
			 *  Autonegotiation is mandatory for 1000BASE-T and
			 * higher-speed BASE-T. When the media type is not set
			 * to auto, only the selected capability is advertised
			 * to the link partner.
			 */

			switch (subtype) {
			case IFM_AUTO:
				/* Pass all abilities. */
				break;
#if 1
			/*
			 * These three cases will be used when mii_phy_auto()
			 * can be used for 10/100 Mbps. Those cases don't
			 * occur at present.
			 */
			case IFM_10_T:
				anar &= ~(ANAR_T4 | ANAR_TX_FD | ANAR_TX);
				break;
			case IFM_100_T4:
				anar &= ~(ANAR_TX_FD | ANAR_TX |
				    ANAR_10_FD | ANAR_10);
				break;
			case IFM_100_TX:
				anar &= ~(ANAR_T4 | ANAR_10_FD | ANAR_10);
				break;
#endif
			default:
				/*
				 * The speed bits in the ANAR register are only
				 * for 10/100.
				 */
				anar &= ~(ANAR_T4 | ANAR_TX_FD | ANAR_TX |
				    ANAR_10_FD | ANAR_10);
				break;
			}

			PHY_WRITE(sc, MII_ANAR, anar);
			DPRINT_DF(dev, "ANAR -> %04hx\n", anar);
			if (sc->mii_flags & MIIF_HAVE_GTCR) {
				uint16_t gtcr = 0;

				if ((subtype == IFM_AUTO) ||
				    (subtype == IFM_1000_T)) {
					if (sc->mii_extcapabilities & EXTSR_1000TFDX)
						gtcr |= GTCR_ADV_1000TFDX;
					if (sc->mii_extcapabilities & EXTSR_1000THDX)
						gtcr |= GTCR_ADV_1000THDX;
				} else {
					/*
					 * Exclude 1000BASE-T if the media
					 * is not fixed to it.
					 */
					gtcr &= ~(GTCR_ADV_1000TFDX | \
					    GTCR_ADV_1000THDX);
				}

				PHY_WRITE(sc, MII_100T2CR, gtcr);
				DPRINT_DF(dev, "GTCR -> %04hx\n", gtcr);
			}

			if (mii_mmd_exist(sc, MDIO_MMD_AN)) {
				int rv;

				rv = mii_phy_auto_cl45(sc);
				if (rv != 0) {
					device_printf(dev,
					    "mii_phy_auto_cl45() failed\n");
					/*
					 * Continue. It's not required to
					 * break or return.
					 */
				}
				/*
				 * Restarting autonegotiation is done in the
				 * above function, so it's not required to
				 * modify the BMCR register.
				 */
				goto finish;
			}
		}
		PHY_WRITE(sc, MII_BMCR, BMCR_AUTOEN | BMCR_STARTNEG);
	}

finish:
	/*
	 * Just let it finish asynchronously.  This is for the benefit of
	 * the tick handler driving autonegotiation.  Don't want 500ms
	 * delays all the time while the system is running!
	 */
	if (sc->mii_flags & MIIF_AUTOTSLEEP) {
		ASSERT_SLEEPABLE();
		sc->mii_flags |= MIIF_DOINGAUTO;
		kpause("miiaut", false, hz >> 1, mii->mii_media.ifm_lock);
		mii_phy_auto_timeout_locked(sc);
		KASSERT((sc->mii_flags & MIIF_DOINGAUTO) == 0);
		cv_broadcast(&sc->mii_nway_cv);
	} else if ((sc->mii_flags & MIIF_DOINGAUTO) == 0) {
		sc->mii_flags |= MIIF_DOINGAUTO;
		callout_reset(&sc->mii_nway_ch, hz >> 1,
		    mii_phy_auto_timeout, sc);
	}
	return EJUSTRETURN;
}

/* Just restart autonegotiation without changing any setting */
int
mii_phy_auto_restart(struct mii_softc *sc)
{
	uint16_t reg;

	PHY_READ(sc, MII_BMCR, &reg);
	reg |= BMCR_STARTNEG;
	PHY_WRITE(sc, MII_BMCR, reg);
	sc->mii_ticks = 0;

	return EJUSTRETURN;
}

static void
mii_phy_auto_timeout_locked(struct mii_softc *sc)
{

	KASSERT(mii_locked(sc->mii_pdata));
	KASSERT(sc->mii_flags & MIIF_DOINGAUTO);

	if (!device_is_active(sc->mii_dev))
		return;

	sc->mii_flags &= ~MIIF_DOINGAUTO;

	/* Update the media status. */
	(void) PHY_SERVICE(sc, sc->mii_pdata, MII_POLLSTAT);
}

static void
mii_phy_auto_timeout(void *arg)
{
	struct mii_softc *sc = arg;

	KASSERT((sc->mii_flags & MIIF_AUTOTSLEEP) == 0);

	if (!device_is_active(sc->mii_dev))
		return;

	mii_lock(sc->mii_pdata);
	mii_phy_auto_timeout_locked(sc);
	mii_unlock(sc->mii_pdata);
}

int
mii_phy_tick(struct mii_softc *sc)
{
	struct mii_data *mii = sc->mii_pdata;
	struct ifmedia_entry *ife = mii->mii_media.ifm_cur;
	uint16_t reg;

	KASSERT(mii_locked(mii));

	/* Just bail now if the interface is down. */
	if ((mii->mii_ifp->if_flags & IFF_UP) == 0)
		return EJUSTRETURN;

	/*
	 * If we're not doing autonegotiation, we don't need to do any extra
	 * work here.  However, we need to check the link status so we can
	 * generate an announcement by returning with 0 if the status changes.
	 */
	if ((IFM_SUBTYPE(ife->ifm_media) != IFM_AUTO) &&
	    (IFM_SUBTYPE(ife->ifm_media) != IFM_1000_T)) {
		/*
		 * Reset autonegotiation timer to 0 just to make sure
		 * the future autonegotiation start with 0.
		 */
		sc->mii_ticks = 0;
		return 0;
	}

	/* Read the status register twice; BMSR_LINK is latch-low. */
	PHY_READ(sc, MII_BMSR, &reg);
	PHY_READ(sc, MII_BMSR, &reg);
	if (reg & BMSR_LINK) {
		/*
		 * Reset autonegotiation timer to 0 in case the link
		 * goes down in the next tick.
		 */
		sc->mii_ticks = 0;
		/* See above. */
		return 0;
	}

	/*
	 * mii_ticks == 0 means it's the first tick after changing the media or
	 * the link became down since the last tick (see above), so return with
	 * 0 to update the status.
	 */
	if (sc->mii_ticks++ == 0)
		return 0;

	/*
	 * Only retry autonegotiation every N seconds.
	 */
	KASSERT(sc->mii_anegticks != 0);
	if (sc->mii_ticks < sc->mii_anegticks)
		return EJUSTRETURN;

	if (mii_phy_auto_restart(sc) == EJUSTRETURN)
		return EJUSTRETURN;

	/*
	 * Might need to generate a status message if autonegotiation
	 * failed.
	 */
	return 0;
}

void
mii_phy_reset(struct mii_softc *sc)
{
	int i;
	uint16_t reg;

	KASSERT(mii_locked(sc->mii_pdata));

	if (sc->mii_flags & MIIF_NOISOLATE)
		reg = BMCR_RESET;
	else
		reg = BMCR_RESET | BMCR_ISO;
	PHY_WRITE(sc, MII_BMCR, reg);

	/* Wait another 500ms for it to complete. */
	for (i = 0; i < 500; i++) {
		PHY_READ(sc, MII_BMCR, &reg);
		if ((reg & BMCR_RESET) == 0)
			break;
		delay(1000);
	}

	if (sc->mii_inst != 0 && ((sc->mii_flags & MIIF_NOISOLATE) == 0))
		PHY_WRITE(sc, MII_BMCR, reg | BMCR_ISO);
}

void
mii_phy_down(struct mii_softc *sc)
{

	KASSERT(mii_locked(sc->mii_pdata));

	if (sc->mii_flags & MIIF_AUTOTSLEEP) {
		while (sc->mii_flags & MIIF_DOINGAUTO) {
			cv_wait(&sc->mii_nway_cv,
			    sc->mii_pdata->mii_media.ifm_lock);
		}
	} else {
		if ((sc->mii_flags & MIIF_DOINGAUTO) != 0 &&
		    callout_halt(&sc->mii_nway_ch,
			sc->mii_pdata->mii_media.ifm_lock) == 0) {
			/*
			 * The callout was scheduled, and we prevented
			 * it from running before it expired, so we are
			 * now responsible for clearing the flag.
			 */
			sc->mii_flags &= ~MIIF_DOINGAUTO;
		}
	}
	KASSERT((sc->mii_flags & MIIF_DOINGAUTO) == 0);
}

void
mii_phy_status(struct mii_softc *sc)
{

	KASSERT(mii_locked(sc->mii_pdata));
	PHY_STATUS(sc);
}

void
mii_phy_update(struct mii_softc *sc, int cmd)
{
	struct mii_data *mii = sc->mii_pdata;
	u_int mii_media_active;
	int   mii_media_status;

	KASSERT(mii_locked(mii));

	mii_media_active = mii->mii_media_active;
	mii_media_status = mii->mii_media_status;

	if (sc->mii_media_active != mii_media_active ||
	    sc->mii_media_status != mii_media_status ||
	    cmd == MII_MEDIACHG) {
		mii_phy_statusmsg(sc);
		(*mii->mii_statchg)(mii->mii_ifp);
		sc->mii_media_active = mii_media_active;
		sc->mii_media_status = mii_media_status;
	}
}

static void
mii_phy_statusmsg(struct mii_softc *sc)
{
	struct mii_data *mii = sc->mii_pdata;
	struct ifnet *ifp = mii->mii_ifp;

	KASSERT(mii_locked(mii));

	if (mii->mii_media_status & IFM_AVALID) {
		if (mii->mii_media_status & IFM_ACTIVE)
			if_link_state_change(ifp, LINK_STATE_UP);
		else
			if_link_state_change(ifp, LINK_STATE_DOWN);
	} else
		if_link_state_change(ifp, LINK_STATE_UNKNOWN);

	/* XXX NET_MPSAFE */
	ifp->if_baudrate = ifmedia_baudrate(mii->mii_media_active);
}

#define	ADD(m, c)	ifmedia_add(&mii->mii_media, (m), (c), NULL)
#define	PRINT(n)	aprint_normal("%s%s", sep, (n)); sep = ", "

void
mii_phy_add_media(struct mii_softc *sc)
{
	struct mii_data *mii = sc->mii_pdata;
	device_t self = sc->mii_dev;
	const char *sep = "";

	aprint_normal_dev(self, "");

	/*
	 * Set the autonegotiation timer for 10/100 media.  Gigabit media is
	 * handled below.
	 */
	mii_lock(mii);
	sc->mii_anegticks = MII_ANEGTICKS;
	mii_unlock(mii);

	/* This flag is static; no need to lock. */
	if ((sc->mii_flags & MIIF_NOISOLATE) == 0) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_NONE, 0, sc->mii_inst),
		    MII_MEDIA_NONE);
		PRINT("none");
	}

	/* mii_flag is static; no need to lock. */
	if ((sc->mii_flags & MIIF_CL45_ONLY) == 0)
		mii_phy_add_media_cl22(sc, sep);

	if ((sc->mii_flags & MIIF_HAVE_CL45) != 0)
		mii_phy_add_media_cl45(sc, sep);

	if (((sc->mii_flags & MIIF_CL45_ONLY) != 0) ||
	    ((sc->mii_capabilities & BMSR_ANEG) != 0)) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_AUTO, 0, sc->mii_inst),
		    MII_NMEDIA);	/* intentionally invalid index */
		PRINT("auto");
	}

	aprint_normal("\n");
	if (!pmf_device_register(self, NULL, mii_phy_resume)) {
		aprint_error_dev(self, "couldn't establish power handler\n");
	}
}

/*
 * Initialize generic PHY media based on BMSR, called when a PHY is
 * attached.  We expect to be set up to print a comma-separated list
 * of media names.  Does not print a newline.
 */
void
mii_phy_add_media_cl22(struct mii_softc *sc, const char *sep)
{
	struct mii_data *mii = sc->mii_pdata;
//	device_t self = sc->mii_dev;
	int fdx = 0;

	if ((sc->mii_capabilities & BMSR_MEDIAMASK) == 0 &&
	    (sc->mii_extcapabilities & EXTSR_MEDIAMASK) == 0) {
//		aprint_error("no media present\n");
		return;
	}

	/*
	 * There are different interpretations for the bits in
	 * HomePNA PHYs.  And there is really only one media type
	 * that is supported.  This flag is also static, and so
	 * no need to lock.
	 */
	if (sc->mii_flags & MIIF_IS_HPNA) {
		if (sc->mii_capabilities & BMSR_10THDX) {
			ADD(IFM_MAKEWORD(IFM_ETHER, IFM_HPNA_1, 0,
					 sc->mii_inst),
			    MII_MEDIA_10_T);
			PRINT("HomePNA1");
		}
		return;
	}

	if (sc->mii_capabilities & BMSR_10THDX) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_10_T, 0, sc->mii_inst),
		    MII_MEDIA_10_T);
		PRINT("10baseT");
	}
	if (sc->mii_capabilities & BMSR_10TFDX) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_10_T, IFM_FDX, sc->mii_inst),
		    MII_MEDIA_10_T_FDX);
		PRINT("10baseT-FDX");
		fdx = 1;
	}
	if (sc->mii_capabilities & BMSR_100TXHDX) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_100_TX, 0, sc->mii_inst),
		    MII_MEDIA_100_TX);
		PRINT("100baseTX");
	}
	if (sc->mii_capabilities & BMSR_100TXFDX) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_100_TX, IFM_FDX, sc->mii_inst),
		    MII_MEDIA_100_TX_FDX);
		PRINT("100baseTX-FDX");
		fdx = 1;
	}
	if (sc->mii_capabilities & BMSR_100T4) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_100_T4, 0, sc->mii_inst),
		    MII_MEDIA_100_T4);
		PRINT("100baseT4");
	}

	if (sc->mii_extcapabilities & EXTSR_MEDIAMASK) {
		/*
		 * XXX Right now only handle 1000SX and 1000TX.  Need
		 * XXX to handle 1000LX and 1000CX some how.
		 *
		 * Note since it can take 5 seconds to auto-negotiate
		 * a gigabit link, we make anegticks 10 seconds for
		 * all the gigabit media types.
		 */
		if (sc->mii_extcapabilities & EXTSR_1000XHDX) {
			mii_lock(mii);
			sc->mii_anegticks = MII_ANEGTICKS_GIGE;
			sc->mii_flags |= MIIF_IS_1000X;
			mii_unlock(mii);
			ADD(IFM_MAKEWORD(IFM_ETHER, IFM_1000_SX, 0,
			    sc->mii_inst), MII_MEDIA_1000_X);
			PRINT("1000baseSX");
		}
		if (sc->mii_extcapabilities & EXTSR_1000XFDX) {
			mii_lock(mii);
			sc->mii_anegticks = MII_ANEGTICKS_GIGE;
			sc->mii_flags |= MIIF_IS_1000X;
			mii_unlock(mii);
			ADD(IFM_MAKEWORD(IFM_ETHER, IFM_1000_SX, IFM_FDX,
			    sc->mii_inst), MII_MEDIA_1000_X_FDX);
			PRINT("1000baseSX-FDX");
			fdx = 1;
		}

		/*
		 * 1000baseT media needs to be able to manipulate
		 * master/slave mode.  We set IFM_ETH_MASTER in
		 * the "don't care mask" and filter it out when
		 * the media is set.
		 *
		 * All 1000baseT PHYs have a 1000baseT control register.
		 */
		if (sc->mii_extcapabilities & EXTSR_1000THDX) {
			mii_lock(mii);
			sc->mii_anegticks = MII_ANEGTICKS_GIGE;
			sc->mii_flags |= MIIF_HAVE_GTCR;
			mii->mii_media.ifm_mask |= IFM_ETH_MASTER;
			mii_unlock(mii);
			ADD(IFM_MAKEWORD(IFM_ETHER, IFM_1000_T, 0,
			    sc->mii_inst), MII_MEDIA_1000_T);
			PRINT("1000baseT");
		}
		if (sc->mii_extcapabilities & EXTSR_1000TFDX) {
			mii_lock(mii);
			sc->mii_anegticks = MII_ANEGTICKS_GIGE;
			sc->mii_flags |= MIIF_HAVE_GTCR;
			mii->mii_media.ifm_mask |= IFM_ETH_MASTER;
			mii_unlock(mii);
			ADD(IFM_MAKEWORD(IFM_ETHER, IFM_1000_T, IFM_FDX,
			    sc->mii_inst), MII_MEDIA_1000_T_FDX);
			PRINT("1000baseT-FDX");
			fdx = 1;
		}
	}

	/* This flag is static; no need to lock. */
	if (fdx != 0 && (sc->mii_flags & MIIF_DOPAUSE)) {
		mii_lock(mii);
		mii->mii_media.ifm_mask |= IFM_ETH_FMASK;
		mii_unlock(mii);
	}
}

/*
 * Initialize generic PHY media based on BMSR, called when a PHY is
 * attached.  We expect to be set up to print a comma-separated list
 * of media names.  Does not print a newline.
 */
void
mii_phy_add_media_cl45(struct mii_softc *sc, const char *sep)
{
	struct mii_data *mii = sc->mii_pdata;
	device_t self = sc->mii_dev;
	uint16_t stat2, exa, exa2, exap2mp, exa2p5g5g, exa25g, exa40g100g;
	uint16_t exa40g100g2, exa200g, exa400g, exabaset1, exabaseh, exa50g;
	u_int ifm_mask = 0;
	int anegticks = 0;
	int fdx = 0;
	int rv;

#if 0
	if ((sc->mii_capabilities & BMSR_MEDIAMASK) == 0 &&
	    (sc->mii_extcapabilities & EXTSR_MEDIAMASK) == 0) {
//		aprint_error("no media present\n");
		return;
	}
#endif

	/* Clear ability related variables. */
	stat2 = exa = exa2 = exap2mp = exa2p5g5g = exa25g = 0;
	exa40g100g = exa40g100g2 = 0;
	exa200g = exa400g = exabaset1 = exabaseh = exa50g = 0;

	mii_lock(mii);

	rv = mmd_read(sc, MDIO_MMD_PMAPMD, MDIO_PMAPMD_STAT2, &stat2);
	if (rv != 0) {
		aprint_error_dev(self, "failed to access PMAPMD_STAT2\n");
		mii_unlock(mii);
		return;
	}
	if ((stat2 & PMAPMD_STAT2_EXTABLTY) == 0) {
		/* No register 1.11. Also assume 1.25 doesn't exist. */
		goto addmedia;
	}

	/* It has register 1.11. Read it. */
	rv = mmd_read(sc, MDIO_MMD_PMAPMD, MDIO_PMAPMD_EXTABLTY, &exa);
	if (rv != 0)
		aprint_error_dev(self, "failed to access PMAPMD_EXTABLTY\n");

	if ((exa & PMAPMD_EXTABLTY_P2MP) != 0) {
		rv = mmd_read(sc, MDIO_MMD_PMAPMD,
		    MDIO_PMAPMD_EXTABLTY_10G_EPON, &exap2mp);
		if (rv != 0) {
			aprint_error_dev(self,
			    "failed to access PMAPMD_EXTABLTY_10G_EPON\n");
		}
		if (exap2mp != 0)
			aprint_error_dev(self,
			    "P2MP(10G_EPON) is not supported yet(%04hx)\n",
				exap2mp);
	}

	if ((exa & PMAPMD_EXTABLTY_2P5G_5G) != 0) {
		rv = mmd_read(sc, MDIO_MMD_PMAPMD, MDIO_PMAPMD_EXTABLTY_2P5G5G,
		    &exa2p5g5g);
		if (rv != 0) {
			aprint_error_dev(self,
			    "failed to access PMAPMD_EXTABLTY_2P5G5G\n");
		}
	}

	if ((exa & PMAPMD_EXTABLTY_25G) != 0) {
		rv = mmd_read(sc, MDIO_MMD_PMAPMD, MDIO_PMAPMD_EXTABLTY_25G,
		    &exa25g);
		if (rv != 0) {
			aprint_error_dev(self,
			    "failed to access PMAPMD_EXTABLTY_25G\n");
		}
	}

	if ((exa & PMAPMD_EXTABLTY_40G_100G) != 0) {
		rv = mmd_read(sc, MDIO_MMD_PMAPMD,
		    MDIO_PMAPMD_EXTABLTY_40G100G, &exa40g100g);
		if (rv != 0) {
			aprint_error_dev(self,
			    "failed to access PMAPMD_EXTABLTY_40G100G\n");
		}
	}

	/*
	 * There is no bit for the existence of PMAPMD_EXTABLTY_400G100G2,
	 * so just read it.
	 */
	rv = mmd_read(sc, MDIO_MMD_PMAPMD, MDIO_PMAPMD_EXTABLTY_40G100G2,
	    &exa40g100g2);
	if (rv != 0)
		aprint_error_dev(self,
		    "failed to access PMAPMD_EXTABLTY_40G100G2\n");

	if ((exa & PMAPMD_EXTABLTY_2HG_4HG) != 0) {
		rv = mmd_read(sc, MDIO_MMD_PMAPMD,
		    MDIO_PMAPMD_EXTABLTY_200G, &exa200g);
		if (rv != 0) {
			aprint_error_dev(self,
			    "failed to access PMAPMD_EXTABLTY_200G\n");
		}
		rv = mmd_read(sc, MDIO_MMD_PMAPMD,
		    MDIO_PMAPMD_EXTABLTY_400G, &exa400g);
		if (rv != 0) {
			aprint_error_dev(self,
			    "failed to access PMAPMD_EXTABLTY_400G\n");
		}
	}

	if ((exa & PMAPMD_EXTABLTY_BASE_T1) != 0) {
		rv = mmd_read(sc, MDIO_MMD_PMAPMD,
		    MDIO_PMAPMD_EXTABLTY_BASE_T1, &exabaset1);
		if (rv != 0) {
			aprint_error_dev(self,
			    "failed to access PMAPMD_EXTABLTY_BASE_T1\n");
		}
	}

	if ((exa & PMAPMD_EXTABLTY_BASE_H) != 0) {
		rv = mmd_read(sc, MDIO_MMD_PMAPMD,
		    MDIO_PMAPMD_EXTABLTY_BASE_H, &exabaseh);
		if (rv != 0) {
			aprint_error_dev(self,
			    "failed to access PMAPMD_EXTABLTY_BASE_H\n");
		}
	}

	/*
	 * There is no bit for the existence of PMAPMD_EXTABLTY2, so just
	 * read it.
	 */
	rv = mmd_read(sc, MDIO_MMD_PMAPMD, MDIO_PMAPMD_EXTABLTY2, &exa2);
	if (rv != 0)
		aprint_error_dev(self, "failed to access PMAPMD_EXTABLTY2\n");

	if ((exa2 & PMAPMD_EXTABLTY2_50G) != 0) {
		rv = mmd_read(sc, MDIO_MMD_PMAPMD, MDIO_PMAPMD_EXTABLTY_50G,
		    &exa50g);
		if (rv != 0) {
			aprint_error_dev(self,
			    "failed to access PMAPMD_EXTABLTY_50G\n");
		}
	}

addmedia:
	mii_unlock(mii);

	/*
	 * If the PHY has no clause 22 registers, get supported media types
	 * from clause 45 registers. If it has both clause 22 and clause 45
	 * registers, use clause 22 registers to get 10/100/1000 Mbps abilities
	 * because they provide more detailed information for speeds up to
	 * 1000Mbps.
	 */
	if ((sc->mii_flags & MIIF_CL45_ONLY) != 0) {
		if (exa & PMAPMD_EXTABLTY_10_T) {
			ADD(IFM_MAKEWORD(IFM_ETHER, IFM_10_T, IFM_FDX, sc->mii_inst),
			    MII_MEDIA_10_T_FDX);
			PRINT("10baseT-FDX");
			fdx = 1;
		}
		if (exa & PMAPMD_EXTABLTY_100_TX) {
			ADD(IFM_MAKEWORD(IFM_ETHER, IFM_100_TX, IFM_FDX, sc->mii_inst),
			    MII_MEDIA_100_TX_FDX);
			PRINT("100baseTX-FDX");
			fdx = 1;
		}
		if (exa & PMAPMD_EXTABLTY_1000_T) {
			ADD(IFM_MAKEWORD(IFM_ETHER, IFM_1000_T, IFM_FDX, sc->mii_inst),
			    MII_MEDIA_1000_T_FDX);
			PRINT("1000baseT-FDX");
			fdx = 1;
			anegticks = MII_ANEGTICKS_GIGE;
			ifm_mask |= IFM_ETH_MASTER;
		}

#if 0
		if (sc->mii_extcapabilities & EXTSR_MEDIAMASK) {
			/*
			 * XXX Right now only handle 1000SX and 1000TX.  Need
			 * XXX to handle 1000LX and 1000CX some how.
			 *
			 * Note since it can take 5 seconds to auto-negotiate
			 * a gigabit link, we make anegticks 10 seconds for
			 * all the gigabit media types.
			 */
			if (sc->mii_extcapabilities & EXTSR_1000XHDX) {
				mii_lock(mii);
				sc->mii_flags |= MIIF_IS_1000X;
				mii_unlock(mii);
				ADD(IFM_MAKEWORD(IFM_ETHER, IFM_1000_SX, 0,
					sc->mii_inst), MII_MEDIA_1000_X);
				PRINT("1000baseSX");
			}
			if (sc->mii_extcapabilities & EXTSR_1000XFDX) {
				mii_lock(mii);
				sc->mii_anegticks = MII_ANEGTICKS_GIGE;
				sc->mii_flags |= MIIF_IS_1000X;
				mii_unlock(mii);
				ADD(IFM_MAKEWORD(IFM_ETHER, IFM_1000_SX, IFM_FDX,
					sc->mii_inst), MII_MEDIA_1000_X_FDX);
				PRINT("1000baseSX-FDX");
				fdx = 1;
			}

			/*
			 * 1000baseT media needs to be able to manipulate
			 * master/slave mode.  We set IFM_ETH_MASTER in
			 * the "don't care mask" and filter it out when
			 * the media is set.
			 *
			 * All 1000baseT PHYs have a 1000baseT control register.
			 */
			if (sc->mii_extcapabilities & EXTSR_1000THDX) {
				mii_lock(mii);
				sc->mii_anegticks = MII_ANEGTICKS_GIGE;
				sc->mii_flags |= MIIF_HAVE_GTCR;
				mii->mii_media.ifm_mask |= IFM_ETH_MASTER;
				mii_unlock(mii);
				ADD(IFM_MAKEWORD(IFM_ETHER, IFM_1000_T, 0,
					sc->mii_inst), MII_MEDIA_1000_T);
				PRINT("1000baseT");
			}
			if (sc->mii_extcapabilities & EXTSR_1000TFDX) {
				mii_lock(mii);
				sc->mii_anegticks = MII_ANEGTICKS_GIGE;
				sc->mii_flags |= MIIF_HAVE_GTCR;
				mii->mii_media.ifm_mask |= IFM_ETH_MASTER;
				mii_unlock(mii);
				ADD(IFM_MAKEWORD(IFM_ETHER, IFM_1000_T, IFM_FDX,
					sc->mii_inst), MII_MEDIA_1000_T_FDX);
				PRINT("1000baseT-FDX");
				fdx = 1;
			}
		}
#endif
	}

	if (exa & PMAPMD_EXTABLTY_1000_KX) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_1000_KX, IFM_FDX,
			sc->mii_inst), MII_MEDIA_1000_KX_FDX);
		PRINT("1000baseKX-FDX");
		fdx = 1;
		anegticks = MII_ANEGTICKS_GIGE;
	}

	/* 2.5G */
	if (exa2p5g5g & PMAPMD_EXTABLTY_2P5G5G_2P5G_KX) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_2500_KX, IFM_FDX,
			sc->mii_inst), MII_MEDIA_2500_KX_FDX);
		PRINT("2500baseKX");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa2p5g5g & PMAPMD_EXTABLTY_2P5G5G_2P5G_T) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_2500_T, IFM_FDX,
			sc->mii_inst), MII_MEDIA_2500_T_FDX);
		PRINT("2500baseT-FDX");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE;
	}
	/* 5G */
	if (exa2p5g5g & PMAPMD_EXTABLTY_2P5G5G_5G_KR) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_5000_KR, IFM_FDX,
			sc->mii_inst), MII_MEDIA_5000_KR_FDX);
		PRINT("5GbaseKR-FDX");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa2p5g5g & PMAPMD_EXTABLTY_2P5G5G_5G_T) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_5000_T, IFM_FDX,
			sc->mii_inst), MII_MEDIA_5000_T_FDX);
		PRINT("5GbaseT-FDX");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}

	/* 10G */
	if (stat2 & PMAPMD_STAT2_10G_SR_ABLTY) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_10G_SR, IFM_FDX, sc->mii_inst),
		    MII_MEDIA_10G_SR);
		PRINT("10GbaseSR-FDX");
		fdx = 1;
		anegticks = MII_ANEGTICKS_GIGE;	/* XXX */
	}
	if (stat2 & PMAPMD_STAT2_10G_LR_ABLTY) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_10G_LR, IFM_FDX, sc->mii_inst),
		    MII_MEDIA_10G_LR);
		PRINT("10GbaseLR-FDX");
		fdx = 1;
		anegticks = MII_ANEGTICKS_GIGE;	/* XXX */
	}
	if (stat2 & PMAPMD_STAT2_10G_ER_ABLTY) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_10G_ER, IFM_FDX, sc->mii_inst),
		    MII_MEDIA_10G_ER);
		PRINT("10GbaseER-FDX");
		fdx = 1;
		anegticks = MII_ANEGTICKS_GIGE;	/* XXX */
	}
	if (stat2 & PMAPMD_STAT2_10G_LX4_ABLTY) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_10G_LX4, IFM_FDX, sc->mii_inst),
		    MII_MEDIA_10G_LX4);
		PRINT("10GbaseLX4-FDX");
		fdx = 1;
		anegticks = MII_ANEGTICKS_GIGE;	/* XXX */
	}
	if (stat2 & PMAPMD_STAT2_10G_SW_ABLTY) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_10G_SW, IFM_FDX, sc->mii_inst),
		    MII_MEDIA_10G_SW);
		PRINT("10GbaseSW-FDX");
		fdx = 1;
		anegticks = MII_ANEGTICKS_GIGE;	/* XXX */
	}
	if (stat2 & PMAPMD_STAT2_10G_LW_ABLTY) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_10G_LW, IFM_FDX, sc->mii_inst),
		    MII_MEDIA_10G_LW);
		PRINT("10GbaseLW-FDX");
		fdx = 1;
		anegticks = MII_ANEGTICKS_GIGE;	/* XXX */
	}
	if (stat2 & PMAPMD_STAT2_10G_EW_ABLTY) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_10G_EW, IFM_FDX, sc->mii_inst),
		    MII_MEDIA_10G_EW);
		PRINT("10GbaseEW-FDX");
		fdx = 1;
		anegticks = MII_ANEGTICKS_GIGE;	/* XXX */
	}

	if (exa & PMAPMD_EXTABLTY_10G_KR) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_10G_KR, IFM_FDX, sc->mii_inst),
		    MII_MEDIA_10G_KR);
		PRINT("10GbaseKR-FDX");
		fdx = 1;
		anegticks = MII_ANEGTICKS_GIGE;	/* XXX */
	}
	if (exa & PMAPMD_EXTABLTY_10G_KX4) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_10G_KX4, IFM_FDX, sc->mii_inst),
		    MII_MEDIA_10G_KX4);
		PRINT("10GbaseKX4-FDX");
		fdx = 1;
		anegticks = MII_ANEGTICKS_GIGE;	/* XXX */
	}
	if (exa & PMAPMD_EXTABLTY_10G_T) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_10G_T, IFM_FDX, sc->mii_inst),
		    MII_MEDIA_10G_T);
		PRINT("10GbaseT-FDX");
		fdx = 1;
		anegticks = MII_ANEGTICKS_GIGE;	/* XXX */
	}
	if (exa & PMAPMD_EXTABLTY_10G_LRM) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_10G_LRM, IFM_FDX, sc->mii_inst),
		    MII_MEDIA_10G_LRM);
		PRINT("10GbaseLRM-FDX");
		fdx = 1;
		anegticks = MII_ANEGTICKS_GIGE;	/* XXX */
	}
	if (exa & PMAPMD_EXTABLTY_10G_CX4) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_10G_CX4, IFM_FDX, sc->mii_inst),
		    MII_MEDIA_10G_CX4);
		PRINT("10GbaseCX4-FDX");
		fdx = 1;
		anegticks = MII_ANEGTICKS_GIGE;	/* XXX */
	}

	/* 25G */
	if (exa25g & PMAPMD_EXTABLTY_25G_ER) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_25G_ER, IFM_FDX,
			sc->mii_inst), MII_MEDIA_25G_ER);
		PRINT("25GbaseER");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa25g & PMAPMD_EXTABLTY_25G_LR) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_25G_LR, IFM_FDX,
			sc->mii_inst), MII_MEDIA_25G_LR);
		PRINT("25GbaseLR");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa25g & PMAPMD_EXTABLTY_25G_T) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_25G_T, IFM_FDX,
			sc->mii_inst), MII_MEDIA_25G_T);
		PRINT("25GbaseT");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa25g & PMAPMD_EXTABLTY_25G_SR) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_25G_SR, IFM_FDX,
			sc->mii_inst), MII_MEDIA_25G_SR);
		PRINT("25GbaseSR");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa25g & PMAPMD_EXTABLTY_25G_CR) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_25G_CR, IFM_FDX,
			sc->mii_inst), MII_MEDIA_25G_CR);
		PRINT("25GbaseCR");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa25g & PMAPMD_EXTABLTY_25G_CR_S) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_25G_CR_S, IFM_FDX,
			sc->mii_inst), MII_MEDIA_25G_CR_S);
		PRINT("25GbaseCRS");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa25g & PMAPMD_EXTABLTY_25G_KR) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_25G_KR, IFM_FDX,
			sc->mii_inst), MII_MEDIA_25G_KR);
		PRINT("25GbaseKR");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa25g & PMAPMD_EXTABLTY_25G_KR_S) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_25G_KR_S, IFM_FDX,
			sc->mii_inst), MII_MEDIA_25G_KR_S);
		PRINT("25GbaseKRS");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}

	/* 40G */
	if (exa40g100g & PMAPMD_EXTABLTY_40G100G_40G_T) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_40G_T, IFM_FDX,
			sc->mii_inst), MII_MEDIA_40G_T);
		PRINT("40GbaseT");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa40g100g & PMAPMD_EXTABLTY_40G100G_40G_ER4) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_40G_ER4, IFM_FDX,
			sc->mii_inst), MII_MEDIA_40G_ER4);
		PRINT("40GbaseER4");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa40g100g & PMAPMD_EXTABLTY_40G100G_40G_FR) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_40G_FR, IFM_FDX,
			sc->mii_inst), MII_MEDIA_40G_FR);
		PRINT("40GbaseFR");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa40g100g & PMAPMD_EXTABLTY_40G100G_40G_LR4) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_40G_LR4, IFM_FDX,
			sc->mii_inst), MII_MEDIA_40G_LR4);
		PRINT("40GbaseLR4");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa40g100g & PMAPMD_EXTABLTY_40G100G_40G_SR4) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_40G_SR4, IFM_FDX,
			sc->mii_inst), MII_MEDIA_40G_SR4);
		PRINT("40GbaseSR4");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa40g100g & PMAPMD_EXTABLTY_40G100G_40G_CR4) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_40G_CR4, IFM_FDX,
			sc->mii_inst), MII_MEDIA_40G_CR4);
		PRINT("40GbaseCR4");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa40g100g & PMAPMD_EXTABLTY_40G100G_40G_KR4) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_40G_KR4, IFM_FDX,
			sc->mii_inst), MII_MEDIA_40G_KR4);
		PRINT("40GbaseKR4");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	/* 50G */
	if (exa50g & PMAPMD_EXTABLTY_50G_ER) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_50G_ER, IFM_FDX,
			sc->mii_inst), MII_MEDIA_50G_ER);
		PRINT("50GbaseER");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa50g & PMAPMD_EXTABLTY_50G_LR) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_50G_LR, IFM_FDX,
			sc->mii_inst), MII_MEDIA_50G_LR);
		PRINT("50GbaseLR");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa50g & PMAPMD_EXTABLTY_50G_FR) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_50G_FR, IFM_FDX,
			sc->mii_inst), MII_MEDIA_50G_FR);
		PRINT("50GbaseFR");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa50g & PMAPMD_EXTABLTY_50G_SR) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_50G_SR, IFM_FDX,
			sc->mii_inst), MII_MEDIA_50G_SR);
		PRINT("50GbaseSR");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa50g & PMAPMD_EXTABLTY_50G_CR) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_50G_CR, IFM_FDX,
			sc->mii_inst), MII_MEDIA_50G_CR);
		PRINT("50GbaseCR");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa50g & PMAPMD_EXTABLTY_50G_KR) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_50G_KR, IFM_FDX,
			sc->mii_inst), MII_MEDIA_50G_KR);
		PRINT("50GbaseKR");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	/* 100G */
	if (exa40g100g & PMAPMD_EXTABLTY_40G100G_100G_CR4) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_100G_CR4, IFM_FDX,
			sc->mii_inst), MII_MEDIA_100G_CR4);
		PRINT("100GbaseCR4");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa40g100g & PMAPMD_EXTABLTY_40G100G_100G_KR4) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_100G_KR4, IFM_FDX,
			sc->mii_inst), MII_MEDIA_100G_KR4);
		PRINT("100GbaseKR4");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa40g100g & PMAPMD_EXTABLTY_40G100G_100G_KP4) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_100G_KP4, IFM_FDX,
			sc->mii_inst), MII_MEDIA_100G_KP4);
		PRINT("100GbaseKP4");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa40g100g & PMAPMD_EXTABLTY_40G100G_100G_ER4) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_100G_ER4, IFM_FDX,
			sc->mii_inst), MII_MEDIA_100G_ER4);
		PRINT("100GbaseER4");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa40g100g & PMAPMD_EXTABLTY_40G100G_100G_LR4) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_100G_LR4, IFM_FDX,
			sc->mii_inst), MII_MEDIA_100G_LR4);
		PRINT("100GbaseLR4");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa40g100g & PMAPMD_EXTABLTY_40G100G_100G_SR10) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_100G_SR10, IFM_FDX,
			sc->mii_inst), MII_MEDIA_100G_SR10);
		PRINT("100GbaseSR10");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa40g100g & PMAPMD_EXTABLTY_40G100G_100G_CR10) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_100G_CR10, IFM_FDX,
			sc->mii_inst), MII_MEDIA_100G_CR10);
		PRINT("100GbaseCR10");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa40g100g & PMAPMD_EXTABLTY_40G100G_100G_SR4) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_100G_SR4, IFM_FDX,
			sc->mii_inst), MII_MEDIA_100G_SR4);
		PRINT("100GbaseSR4");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}

	if (exa40g100g2 & PMAPMD_EXTABLTY_40G100G2_100G_SR2) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_100G_SR2, IFM_FDX,
			sc->mii_inst), MII_MEDIA_100G_SR2);
		PRINT("100GbaseSR2");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa40g100g2 & PMAPMD_EXTABLTY_40G100G2_100G_CR2) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_100G_CR2, IFM_FDX,
			sc->mii_inst), MII_MEDIA_100G_CR2);
		PRINT("100GbaseCR2");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa40g100g2 & PMAPMD_EXTABLTY_40G100G2_100G_KR2) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_100G_KR2, IFM_FDX,
			sc->mii_inst), MII_MEDIA_100G_KR2);
		PRINT("100GbaseKR2");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa40g100g2 & PMAPMD_EXTABLTY_40G100G2_100G_ZR) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_100G_ZR, IFM_FDX,
			sc->mii_inst), MII_MEDIA_100G_ZR);
		PRINT("100GbaseZR");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa40g100g2 & PMAPMD_EXTABLTY_40G100G2_100G_LR1) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_100G_LR1, IFM_FDX,
			sc->mii_inst), MII_MEDIA_100G_LR1);
		PRINT("100GbaseLR1");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa40g100g2 & PMAPMD_EXTABLTY_40G100G2_100G_FR1) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_100G_FR1, IFM_FDX,
			sc->mii_inst), MII_MEDIA_100G_FR1);
		PRINT("100GbaseFR1");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa40g100g2 & PMAPMD_EXTABLTY_40G100G2_100G_DR) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_100G_DR, IFM_FDX,
			sc->mii_inst), MII_MEDIA_100G_DR);
		PRINT("100GbaseDR");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}

	if (exa200g & PMAPMD_EXTABLTY_200G_ER4) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_200G_ER4, IFM_FDX,
			sc->mii_inst), MII_MEDIA_200G_ER4);
		PRINT("200GbaseER4");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa200g & PMAPMD_EXTABLTY_200G_LR4) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_200G_LR4, IFM_FDX,
			sc->mii_inst), MII_MEDIA_200G_LR4);
		PRINT("200GbaseLR4");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa200g & PMAPMD_EXTABLTY_200G_FR4) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_200G_FR4, IFM_FDX,
			sc->mii_inst), MII_MEDIA_200G_FR4);
		PRINT("200GbaseFR4");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa200g & PMAPMD_EXTABLTY_200G_DR4) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_200G_DR4, IFM_FDX,
			sc->mii_inst), MII_MEDIA_200G_DR4);
		PRINT("200GbaseDR4");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa200g & PMAPMD_EXTABLTY_200G_SR4) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_200G_SR4, IFM_FDX,
			sc->mii_inst), MII_MEDIA_200G_SR4);
		PRINT("200GbaseSR4");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa200g & PMAPMD_EXTABLTY_200G_CR4) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_200G_CR4, IFM_FDX,
			sc->mii_inst), MII_MEDIA_200G_CR4);
		PRINT("200GbaseCR4");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa200g & PMAPMD_EXTABLTY_200G_KR4) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_200G_KR4, IFM_FDX,
			sc->mii_inst), MII_MEDIA_200G_KR4);
		PRINT("200GbaseKR4");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}

	if (exa400g & PMAPMD_EXTABLTY_400G_ER8) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_400G_ER8, IFM_FDX,
			sc->mii_inst), MII_MEDIA_400G_ER8);
		PRINT("400GbaseER8");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa400g & PMAPMD_EXTABLTY_400G_LR4_6) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_400G_LR4_6, IFM_FDX,
			sc->mii_inst), MII_MEDIA_400G_LR4_6);
		PRINT("400GbaseLR46"); /* XXX */
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa400g & PMAPMD_EXTABLTY_400G_FR4) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_400G_FR4, IFM_FDX,
			sc->mii_inst), MII_MEDIA_400G_FR4);
		PRINT("400GbaseFR4");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa400g & PMAPMD_EXTABLTY_400G_SR4P2) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_400G_SR4P2, IFM_FDX,
			sc->mii_inst), MII_MEDIA_400G_SR4P2);
		PRINT("400GbaseSR4.2");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa400g & PMAPMD_EXTABLTY_400G_SR8) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_400G_SR8, IFM_FDX,
			sc->mii_inst), MII_MEDIA_400G_SR8);
		PRINT("400GbaseSR8");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa400g & PMAPMD_EXTABLTY_400G_LR8) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_400G_LR8, IFM_FDX,
			sc->mii_inst), MII_MEDIA_400G_LR8);
		PRINT("400GbaseLR8");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa400g & PMAPMD_EXTABLTY_400G_FR8) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_400G_FR8, IFM_FDX,
			sc->mii_inst), MII_MEDIA_400G_FR8);
		PRINT("400GbaseFR8");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa400g & PMAPMD_EXTABLTY_400G_DR4) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_400G_DR4, IFM_FDX,
			sc->mii_inst), MII_MEDIA_400G_DR4);
		PRINT("400GbaseDR4");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exa400g & PMAPMD_EXTABLTY_400G_SR16) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_400G_SR16, IFM_FDX,
			sc->mii_inst), MII_MEDIA_400G_SR16);
		PRINT("400GbaseSR16");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}

	if (exabaset1 & PMAPMD_EXTABLTY_BASE_T1_10G) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_10G_T1, IFM_FDX,
			sc->mii_inst), MII_MEDIA_10G_T1);
		PRINT("10GbaseT1");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exabaset1 & PMAPMD_EXTABLTY_BASE_T1_5G) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_5000_T1, IFM_FDX,
			sc->mii_inst), MII_MEDIA_5G_T1);
		PRINT("5GbaseT1");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exabaset1 & PMAPMD_EXTABLTY_BASE_T1_2P5G) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_2500_T1, IFM_FDX,
			sc->mii_inst), MII_MEDIA_2P5G_T1);
		PRINT("2500baseT1");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}

	if (exabaset1 & PMAPMD_EXTABLTY_BASE_T1_10_S) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_10_T1S, IFM_FDX,
			sc->mii_inst), MII_MEDIA_10_T1S);
		PRINT("10baseT1S");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exabaset1 & PMAPMD_EXTABLTY_BASE_T1_10_L) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_10_T1L, IFM_FDX,
			sc->mii_inst), MII_MEDIA_10_T1L);
		PRINT("10baseT1L");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exabaset1 & PMAPMD_EXTABLTY_BASE_T1_1000) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_1000_T1, IFM_FDX,
			sc->mii_inst), MII_MEDIA_1000_T1);
		PRINT("1000baseT1");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}
	if (exabaset1 & PMAPMD_EXTABLTY_BASE_T1_100) {
		ADD(IFM_MAKEWORD(IFM_ETHER, IFM_100_T1, IFM_FDX,
			sc->mii_inst), MII_MEDIA_100_T1);
		PRINT("100baseT1");
		fdx = 1;
		anegticks = MII_ANEGTICKS_2P5GE; /* XXX */
	}

	/* This flag is static; no need to lock. */
	if (fdx != 0 && (sc->mii_flags & MIIF_DOPAUSE)) {
		ifm_mask |= IFM_ETH_FMASK;
	}

	mii_lock(mii);
	sc->mii_anegticks |= anegticks;
	mii->mii_media.ifm_mask |= ifm_mask;
	mii_unlock(mii);
}

#undef ADD
#undef PRINT

void
mii_phy_delete_media(struct mii_softc *sc)
{
	struct mii_data *mii = sc->mii_pdata;

	ifmedia_delete_instance(&mii->mii_media, sc->mii_inst);
}

int
mii_phy_activate(device_t self, enum devact act)
{

	switch (act) {
	case DVACT_DEACTIVATE:
		/* XXX Invalidate parent's media setting? */
		return 0;
	default:
		return EOPNOTSUPP;
	}
}

/* ARGSUSED1 */
int
mii_phy_detach(device_t self, int flags)
{
	struct mii_softc *sc = device_private(self);

	/* No mii_lock because mii_flags should be stable by now.  */
	KASSERT((sc->mii_flags & MIIF_DOINGAUTO) == 0);

	if (sc->mii_flags & MIIF_AUTOTSLEEP)
		cv_destroy(&sc->mii_nway_cv);
	else
		callout_destroy(&sc->mii_nway_ch);

	mii_phy_delete_media(sc);

	return 0;
}

const struct mii_phydesc *
mii_phy_match(const struct mii_attach_args *ma, const struct mii_phydesc *mpd)
{

	for (; mpd->mpd_oui != 0; mpd++) {
		if (MII_OUI(ma->mii_id1, ma->mii_id2) == mpd->mpd_oui &&
		    MII_MODEL(ma->mii_id2) == mpd->mpd_model)
			return mpd;
	}
	return NULL;
}

/*
 * Return the flow control status flag from MII_ANAR & MII_ANLPAR.
 */
u_int
mii_phy_flowstatus(struct mii_softc *sc)
{
	uint16_t anar, anlpar;

	KASSERT(mii_locked(sc->mii_pdata));

	if ((sc->mii_flags & MIIF_DOPAUSE) == 0)
		return 0;

	PHY_READ(sc, MII_ANAR, &anar);
	PHY_READ(sc, MII_ANLPAR, &anlpar);

	/* For 1000baseX, the bits are in a different location. */
	if (sc->mii_flags & MIIF_IS_1000X) {
		anar <<= 3;
		anlpar <<= 3;
	}

	if ((anar & ANAR_PAUSE_SYM) & (anlpar & ANLPAR_PAUSE_SYM))
		return (IFM_FLOW | IFM_ETH_TXPAUSE | IFM_ETH_RXPAUSE);

	if ((anar & ANAR_PAUSE_SYM) == 0) {
		if ((anar & ANAR_PAUSE_ASYM) &&
		    ((anlpar & ANLPAR_PAUSE_TOWARDS) == ANLPAR_PAUSE_TOWARDS))
			return (IFM_FLOW | IFM_ETH_TXPAUSE);
		else
			return 0;
	}

	if ((anar & ANAR_PAUSE_ASYM) == 0) {
		if (anlpar & ANLPAR_PAUSE_SYM)
			return (IFM_FLOW | IFM_ETH_TXPAUSE | IFM_ETH_RXPAUSE);
		else
			return 0;
	}

	switch ((anlpar & ANLPAR_PAUSE_TOWARDS)) {
	case ANLPAR_PAUSE_NONE:
		return 0;

	case ANLPAR_PAUSE_ASYM:
		return (IFM_FLOW | IFM_ETH_RXPAUSE);

	default:
		return (IFM_FLOW | IFM_ETH_RXPAUSE | IFM_ETH_TXPAUSE);
	}
	/* NOTREACHED */
}

bool
mii_phy_resume(device_t dv, const pmf_qual_t *qual)
{
	struct mii_softc *sc = device_private(dv);

	mii_lock(sc->mii_pdata);
	PHY_RESET(sc);
	bool rv = PHY_SERVICE(sc, sc->mii_pdata, MII_MEDIACHG) == 0;
	mii_unlock(sc->mii_pdata);

	return rv;
}


/*
 * Given an ifmedia_entry, return the corresponding ANAR value.
 */
uint16_t
mii_anar(struct ifmedia_entry *ife)
{

#ifdef DIAGNOSTIC
	if (ife->ifm_data >= MII_NMEDIA)
		panic("mii_anar");
#endif

	return mii_media_table[ife->ifm_data].mm_anar;
}

void
mii_aprint_flags(struct mii_softc *sc)
{
	device_t dev = sc->mii_dev;
	u_char buf[256];

	snprintb(buf, sizeof(buf), MIIF_FLAGBITS, sc->mii_flags);
	aprint_normal_dev(dev, "%s\n", buf);
}
