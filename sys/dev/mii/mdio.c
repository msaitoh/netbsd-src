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

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD:$");

#ifdef _KERNEL_OPT
#include "opt_mii.h"
#endif

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/device.h>
#include <sys/errno.h>
#include <sys/evcnt.h>
#include <sys/kernel.h>

#include <net/if.h>
#include <net/if_media.h>

#include <dev/mii/mii.h>
#include <dev/mii/miivar.h>
#include <dev/mii/mdio.h>
#include <dev/mii/mdiovar.h>

/* MMD common functions */
static int mdio_mmd_indirect_read(device_t, struct mii_data *, uint16_t,
    uint16_t, uint16_t, uint16_t *);
static bool mdio_mmd_has_devinpackage(uint16_t);
static bool mdio_mmd_has_devpresent(uint16_t);
static bool mdio_mmd_respond_isset(device_t, struct mii_data *, uint16_t,
    uint16_t);

#define MMD_EXCHK_REG8		__BIT(0)
#define MMD_EXCHK_DEVS12	__BIT(1)


const char *mmdname[MDIO_NMMD] = {
	[MDIO_MMD_PMAPMD] = "PMA/PMD",
	[MDIO_MMD_WIS] = "WIS",
	[MDIO_MMD_PCS] = "PCS",
	[MDIO_MMD_PHYXS] = "PHY XS",
	[MDIO_MMD_DTEXS] = "DTE XS",
	[MDIO_MMD_TC] = "TC",
	[MDIO_MMD_AN] = "AN",
	[MDIO_MMD_SEPPMA1] = "Separated PMA(1)",
	[MDIO_MMD_SEPPMA2] = "Separated PMA(2)",
	[MDIO_MMD_SEPPMA3] = "Separated PMA(3)",
	[MDIO_MMD_SEPPMA4] = "Separated PMA(4)",
	[MDIO_MMD_OFDM_PMAPMD] = "OFDM PMA/PMD",
	[MDIO_MMD_PU] = "Power Unit",
	[MDIO_MMD_CL22EXT] = "Clause 22ext",
	[MDIO_MMD_VND1] = "Vendor specific 1",
	[MDIO_MMD_VND2] = "Vendor specific 2",
};

/*
 * This function is used like mmd_indirect_read(). The difference is that this
 * function can be used without mii_softc but mmd_indirect_read() can't.
 */
static int
mdio_mmd_indirect_read(device_t parent, struct mii_data *mii,
    uint16_t phyaddr, uint16_t devaddr, uint16_t regaddr, uint16_t *valp)
{
	int rv;

	rv = (*mii->mii_writereg)(parent, phyaddr,
	    MII_MMDACR, devaddr & ~MMDACR_FUNCMASK);
	if (rv != 0) {
		device_printf(parent, "%s: error(%d) "
		    "reading phy %hu dev %hu reg %hu\n",
		    __func__, rv, phyaddr, devaddr, MII_MMDACR);
		return rv;
	}

	rv = (*mii->mii_writereg)(parent, phyaddr,
	    MII_MMDAADR, regaddr);
	if (rv != 0) {
		device_printf(parent, "%s: error(%d) "
		    "writing phy %hu dev %hu reg %hu val %hu\n",
		    __func__, rv, phyaddr, devaddr, MII_MMDAADR, regaddr);
		return rv;
	}

	rv = (*mii->mii_writereg)(parent, phyaddr,
	    MII_MMDACR, devaddr | MMDACR_FN_DATA);
	if (rv != 0) {
		device_printf(parent, "%s: error(%d) "
		    "writing phy %hu dev %hu reg %hu val %hu\n",
		    __func__, rv, phyaddr, devaddr, MII_MMDACR,
			devaddr | MMDACR_FN_DATA);
		return rv;
	}

	rv = (*mii->mii_readreg)(parent, phyaddr,
	    MII_MMDAADR, valp);

	return rv;
}

/*
 * This function is used like mmd_read(). The difference is that this function
 * can be used without mii_softc but mmd_read() can't.
 */
int
mdio_mmd_read(device_t parent, struct mii_data *mii,
    uint16_t phyaddr, uint16_t devaddr, uint16_t regaddr, uint16_t *valp)
{
	int rv;

	if (mii->mii_mmd_readreg != NULL) {
		rv = (*mii->mii_mmd_readreg)(parent,
		    phyaddr, devaddr, regaddr, valp);
	} else {
		/* Indirect access */
		rv = mdio_mmd_indirect_read(parent, mii,
		    phyaddr, devaddr, regaddr, valp);
	}

	if (rv != 0) {
		device_printf(parent, "%s: error(%d) "
		    "reading phy %hu dev %hu reg %u\n",
		    __func__, rv, phyaddr, devaddr, regaddr);
		return rv;
	}

	return 0;
}

/* Return true if the MMD has the device in package registers (reg 5 & 6) */
static bool
mdio_mmd_has_devinpackage(uint16_t devaddr)
{

	switch (devaddr) {
	case MDIO_MMD_PMAPMD ... MDIO_MMD_SEPPMA4:
	case MDIO_MMD_CL22EXT:
		return true;
	default:
		break;
	}

	return false;
}

/* Return true if the MMD has a device present field in register 8 */
static bool
mdio_mmd_has_devpresent(uint16_t devaddr)
{

	switch (devaddr) {
	case MDIO_MMD_PMAPMD ... MDIO_MMD_DTEXS:
	case MDIO_MMD_SEPPMA1 ... MDIO_MMD_SEPPMA4:
	case MDIO_MMD_VND1 ... MDIO_MMD_VND2:
		return true;
	default:
		break;
	}

	return false;
}

/*
 * Return true if the status register at address 8 has the device-present
 * field and it's set as "respond".
 */
static bool
mdio_mmd_respond_isset(device_t parent, struct mii_data *mii,
    uint16_t phyaddr, uint16_t devaddr)
{
	uint16_t val;
	int rv;

	if (!mdio_mmd_has_devpresent(devaddr))
		return false;

	/* device-present bit in reg 8 */
	rv = mdio_mmd_read(parent, mii, phyaddr, devaddr,
	    MDIO_ANYMMD_STAT, &val);
	if (rv != 0) {
		aprint_error_dev(parent, "%s: error(%d) "
		    "reading MDIO_ANYMMD_STAT in MMD %u\n",
		    __func__, rv, devaddr);
		return false;
	}

	if (__SHIFTOUT(val, ANYMMD_STAT_DEVPRES) ==
	    ANYMMD_STAT_DEVPRES_RESPOND)
		return true;

	return false;
}

/* Return true if a device exists at the specified phyaddr and devaddr. */
bool
mdio_mmd_present(device_t parent, struct mii_data *mii,
    uint16_t phyaddr, uint16_t devaddr)
{
	uint16_t regaddr;
	uint16_t val;
	int rv;

	if (mdio_mmd_has_devpresent(devaddr))
		return mdio_mmd_respond_isset(parent, mii, phyaddr, devaddr);

	if (mdio_mmd_has_devinpackage(devaddr)) {
		uint32_t devices;

		/* DEVS1 */
		regaddr = MDIO_ANYMMD_DEVS1;
		rv = mdio_mmd_read(parent, mii, phyaddr, devaddr, regaddr,
		    &val);
		if (rv != 0)
			goto err;

		devices = val;

		/* DEVS2 */
		regaddr = MDIO_ANYMMD_DEVS2;
		rv = mdio_mmd_read(parent, mii, phyaddr, devaddr, regaddr,
		    &val);
		if (rv != 0)
			goto err;

		devices |= ((uint32_t)val << 16);

		if ((devices == 0) || (devices == __BITS(31, 0)))
			return false;

		return true;
	}

	return false;

err:
	aprint_error_dev(parent, "%s: error(%d) "
	    "reading phy %hu, dev %hu\n",
	    __func__, rv, phyaddr, devaddr);
	return false;
}

/*
 * Scan the PHY for MMDs and set the corresponding bits in  sc->mii_mdio_mmds.
 */
void
mdio_scanphy(struct mii_softc *sc)
{
	struct mii_data *mii = sc->mii_pdata;
	device_t dev = sc->mii_dev;
	device_t parent = device_parent(dev);
	u_int phyaddr = sc->mii_phy;
	u_int devaddr;

	for (devaddr = 0; devaddr < MDIO_NMMD; devaddr++) {
		if (mdio_mmd_present(parent, mii, phyaddr, devaddr))
			sc->mii_mdio_mmds |= 1U << devaddr;
	}
}

/* Print MMD device names. */
void
mdio_listmmds(struct mii_softc *sc)
{
	device_t dev = sc->mii_dev;
	u_int devaddr;
	u_int numfound = 0;

	for (devaddr = 0; devaddr < MDIO_NMMD; devaddr++) {
		if ((sc->mii_mdio_mmds & (1U << devaddr)) != 0) {
			const char *name;

			if (numfound == 0)
				aprint_verbose_dev(dev, "MMD:");
			else
				aprint_verbose(",");

			name = mmdname[devaddr];
			if (name != NULL)
				aprint_verbose(" %s", name);
			else
				aprint_verbose(" MMD%u", devaddr);

			/* Found! */
			numfound++;
		}
	}
	if (numfound)
		aprint_verbose("\n");
	else
		aprint_verbose_dev(dev, "No MMD\n");
}
