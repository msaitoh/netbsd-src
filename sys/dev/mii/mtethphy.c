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

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD:$");

#ifdef _KERNEL_OPT
#include "opt_mii.h"
#include "opt_mtgphy.h"
#include "opt_mt2p5gphy.h"
#endif

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/device.h>

#include <net/if.h>
#include <net/if_ether.h>
#include <net/if_media.h>

#include <dev/mii/mii.h>
#include <dev/mii/miivar.h>
#include <dev/mii/mdio.h>
#include <dev/mii/mdiovar.h>

#if defined(MT2P5GPHY_DEBUG) || defined(MTGPHY_DEBUG)
#define MTETHPHY_DEBUG	/* Enable debug macros defined in mtethphy_debug.h */
#endif

#include <dev/mii/mtethphyreg.h>
#include <dev/mii/mtethphyvar.h>
#include <dev/mii/mtethphy_debug.h>

/* Auto MDI/MDI-X. */
static u_int mtethphy_hw_2_eth_mdi_ctrl(uint16_t);
static uint16_t mtethphy_eth_mdi_ctrl_2_hw(u_int);

/* Sysctl. */
static int mtethphy_dumpreg_cl22(struct mii_softc *, uint16_t, uint16_t);
static int mtethphy_dumpreg_cl45_fromto(struct mii_softc *, uint16_t,
    u_int, u_int);


/* Token ring related functions. */
int
mtethphy_tkr_io(struct mii_softc *sc, bool read,
    uint8_t channel, uint8_t node, uint8_t daddr)
{
	uint16_t command;

	command = 0x8000 |	/* from Linux */
	    __SHIFTIN(channel, DEBUG_IO_CHAN) |
	    __SHIFTIN(node, DEBUG_IO_NODE) | __SHIFTIN(daddr, DEBUG_IO_DADDR);
	if (read == TKR_READ)
		command |= DEBUG_IO_READ;

	return PHY_WRITE(sc, MTETHPHY_DEBUG_IO, command);
}

int
mtethphy_tkr_read_paged(struct mii_softc *sc, uint8_t channel, uint8_t node,
    uint8_t daddr, uint32_t *val)
{
	struct mii_data *mii __diagused = sc->mii_pdata;
	uint16_t lo, hi;
	int rv;

	KASSERT(mii_locked(mii));

	rv = mtethphy_tkr_io(sc, TKR_READ, channel, node, daddr);
	rv |= PHY_READ(sc, MTETHPHY_DEBUG_LO, &lo);
	rv |= PHY_READ(sc, MTETHPHY_DEBUG_HI, &hi);

	*val = (hi << 16) | lo;

	return rv;
}

int
mtethphy_tkr_write_paged(struct mii_softc *sc, uint8_t channel, uint8_t node,
    uint8_t daddr, uint32_t val)
{
	struct mii_data *mii __diagused = sc->mii_pdata;
	uint16_t lo, hi;
	int rv;

	KASSERT(mii_locked(mii));

	lo = val & __BITS(15, 0);
	hi = val >> 16;

	rv = PHY_WRITE(sc, MTETHPHY_DEBUG_LO, lo);
	if (rv != 0)
		return rv;
	rv = PHY_WRITE(sc, MTETHPHY_DEBUG_HI, hi);
	if (rv != 0)
		return rv;

	return mtethphy_tkr_io(sc, TKR_WRITE, channel, node, daddr);
}

int
mtethphy_tkr_modify_paged(struct mii_softc *sc, uint8_t channel, uint8_t node,
    uint8_t daddr, uint32_t clear, uint32_t set)
{
	struct mii_data *mii __diagused = sc->mii_pdata;
	uint32_t val;
	int rv;

	KASSERT(mii_locked(mii));

	rv = mtethphy_tkr_read_paged(sc, channel, node, daddr, &val);
	if (rv != 0)
		return rv;

	val &= ~clear;
	val |= set;

	return mtethphy_tkr_write_paged(sc, channel, node, daddr, val);
}

int
mtethphy_tkr_read(struct mii_softc *sc, uint8_t channel, uint8_t node,
    uint8_t daddr, uint32_t *val)
{
	struct mii_data *mii __diagused = sc->mii_pdata;
	int rv, rv2;

	KASSERT(mii_locked(mii));

	rv = PHY_WRITE(sc, MTETHPHY_PAGESEL, MTETHPHY_DEBUG_PAGE);
	if (rv != 0)
		return rv;

	rv = mtethphy_tkr_read_paged(sc, channel, node, daddr, val);

	rv2 = PHY_WRITE(sc, MTETHPHY_PAGESEL, 0);
	if (rv2 == 0)
		return rv;

	return rv2;
}

int
mtethphy_tkr_write(struct mii_softc *sc, uint8_t channel, uint8_t node,
    uint8_t daddr, uint32_t val)
{
	struct mii_data *mii __diagused = sc->mii_pdata;
	int rv, rv2;

	KASSERT(mii_locked(mii));

	rv = PHY_WRITE(sc, MTETHPHY_PAGESEL, MTETHPHY_DEBUG_PAGE);
	if (rv != 0)
		return rv;

	rv = mtethphy_tkr_write_paged(sc, channel, node, daddr, val);

	rv2 = PHY_WRITE(sc, MTETHPHY_PAGESEL, 0);
	if (rv2 == 0)
		return rv;

	return rv2;
}

int
mtethphy_reginit_from_table(struct mtethphy_softc *mtsc,
    struct mtethphy_init_table *table, u_int count)
{
	struct mii_softc *sc = &mtsc->sc_mii;
	uint16_t regval0, regval1;
	int rv;

	for (u_int i = 0; i < count; i++) {
		struct mtethphy_init_table *ent = &table[i];
		switch (ent->type) {
		case MTGPHY_REGINIT_TYPE_CL22:
			if (ent->cl22ent.clear == 0xffff) {
				/* Write. */
				rv = PHY_WRITE(sc, ent->cl22ent.addr,
				    ent->cl22ent.set);
				DPRINT_D(mtsc, INIT,
				    "WR CL22 addr 0x%04hx val %04hx\n",
				    ent->cl22ent.addr, ent->cl22ent.set);
				if (rv != 0)
					return rv;
			} else {
				rv = PHY_READ(sc, ent->cl22ent.addr, &regval0);
				DPRINT_D(mtsc, INIT,
				    "RD CL22 addr 0x%04hx val %04hx\n",
				    ent->cl22ent.addr, regval0);
				if (rv != 0)
					return rv;

				regval1 = regval0;
				regval1 &= ~ent->cl22ent.clear;
				regval1 |= ent->cl22ent.set;
				rv = PHY_WRITE(sc, ent->cl22ent.addr, regval1);
				DPRINT_D(mtsc, INIT,
				    "WR CL22 addr 0x%04hx val %04hx\n",
				    ent->cl22ent.addr, regval1);
				if (rv != 0)
					return rv;
			}
			break;
		case MTGPHY_REGINIT_TYPE_CL45:
			if (ent->cl45ent.clear == 0xffff) {
				/* Write. */
				rv = mmd_write(sc, ent->cl45ent.mmd,
				    ent->cl45ent.addr,
				    ent->cl45ent.set);
				DPRINT_D(mtsc, INIT,
				    "WR CL45 MMD %hx addr 0x%04hx val %04hx\n",
				    ent->cl45ent.mmd, ent->cl45ent.addr,
				    ent->cl45ent.set);
				if (rv != 0)
					return rv;
			} else {
#ifdef MTETHPHY_PRINT_RW_ON_MODIFY
				rv = mmd_read(sc, ent->cl45ent.mmd,
				    ent->cl45ent.addr, &regval0);
				DPRINT_D(mtsc, INIT,
				    "RD CL45 MMD %hx addr 0x%04hx val %04hx\n",
				    ent->cl45ent.mmd, ent->cl45ent.addr,
				    regval0);
#endif
				rv = mmd_modify(sc, ent->cl45ent.mmd,
				    ent->cl45ent.addr,
				    ent->cl45ent.clear,
				    ent->cl45ent.set);
#ifdef MTETHPHY_PRINT_RW_ON_MODIFY
				rv = mmd_read(sc, ent->cl45ent.mmd,
				    ent->cl45ent.addr, &regval1);
				DPRINT_D(mtsc, INIT,
				    "WR CL45 MMD %hx addr 0x%04hx val %04hx\n",
				    ent->cl45ent.mmd, ent->cl45ent.addr,
				    regval1);
#endif
				if (rv != 0)
					return rv;
			}
			break;
		case MTGPHY_REGINIT_TYPE_TKR:
			if (ent->tkrent.clear == 0xffffffff) {
				/* Write. */
				rv = mtethphy_tkr_write_paged(sc,
				    ent->tkrent.channel,
				    ent->tkrent.node,
				    ent->tkrent.addr,
				    ent->tkrent.set);
				DPRINT_D(mtsc, INIT,
				    "WR TKR ch %hhx node 0x%hhx addr 0x%02hhx val %08x\n",
				    ent->tkrent.channel,
				    ent->tkrent.node,
				    ent->tkrent.addr,
				    ent->tkrent.set);
				if (rv != 0)
					return rv;
			} else {
#ifdef MTETHPHY_PRINT_RW_ON_MODIFY
				uint32_t oldregval32;
				rv = mtethphy_tkr_read_paged(sc,
				    ent->tkrent.channel,
				    ent->tkrent.node,
				    ent->tkrent.addr,
				    &oldregval32);
				DPRINT_D(mtsc, INIT,
				    "RD TKR ch %hhx node 0x%hhx addr 0x%02hhx val %08x\n",
				    ent->tkrent.channel,
				    ent->tkrent.node,
				    ent->tkrent.addr,
				    oldregval32);
#endif
				rv = mtethphy_tkr_modify_paged(sc,
				    ent->tkrent.channel,
				    ent->tkrent.node,
				    ent->tkrent.addr,
				    ent->tkrent.clear,
				    ent->tkrent.set);
#ifdef MTETHPHY_PRINT_RW_ON_MODIFY
				uint32_t newregval32;
				rv = mtethphy_tkr_read_paged(sc,
				    ent->tkrent.channel,
				    ent->tkrent.node,
				    ent->tkrent.addr,
				    &newregval32);
				DPRINT_D(mtsc, INIT,
				    "WR TKR ch %hhx node 0x%hhx addr 0x%02hhx val %08x\n",
				    ent->tkrent.channel,
				    ent->tkrent.node,
				    ent->tkrent.addr,
				    newregval32);
#endif
				if (rv != 0)
					return rv;
			}
			break;
		default:
			panic("%s: unknown register type(%u)\n",
			    __func__, ent->type);
		}
	}

	return 0;
}

/* Convert a hardware value to the ETHER_MDI_* value. */
static u_int
mtethphy_hw_2_eth_mdi_ctrl(uint16_t val)
{
	u_int rv;

	switch (val) {
	case MDIMDIX_MODE_AUTO:
	case MDIMDIX_MODE_AUTO2:
		rv = ETHER_MDI_CTRL_AUTO;
		break;
	case MDIMDIX_MODE_MDI:
		rv = ETHER_MDI_CTRL_MDI;
		break;
	case MDIMDIX_MODE_MDIX:
		rv = ETHER_MDI_CTRL_MDIX;
		break;
	default:
		panic("%s: wrong value (%hu)\n", __func__, val);
	}

	return rv;
}

/* Convert ETHER_MDI_* value to the hardware value. */
static uint16_t
mtethphy_eth_mdi_ctrl_2_hw(u_int val)
{
	uint16_t rv;

	switch (val) {
	case ETHER_MDI_CTRL_AUTO:
		rv = MDIMDIX_MODE_AUTO;
		break;
	case ETHER_MDI_CTRL_MDI:
		rv = MDIMDIX_MODE_MDI;
		break;
	case ETHER_MDI_CTRL_MDIX:
		rv = MDIMDIX_MODE_MDIX;
		break;
	default:
		panic("%s: worng value (%u)\n", __func__, val);
	}

	return rv;
}

/* Control DOWNSHIFT. */
void
mtethphy_downshift_control(struct mtethphy_softc *mtsc)
{
	struct mii_softc *sc = &mtsc->sc_mii;
	uint16_t regval0, regval1;
	int rv;

	rv = PHY_WRITE(sc, MTETHPHY_PAGESEL, MTETHPHY_EXTEND_1_PAGE);
	rv |= PHY_READ(sc, MTETHPHY_AUX_CSR_P1, &regval0);
	regval1 = regval0 & ~AUX_CSR_P1_DSHIFT_EN;
	if (mtsc->sc_downshift)
		regval1 |= AUX_CSR_P1_DSHIFT_EN;
	rv |= PHY_WRITE(sc, MTETHPHY_AUX_CSR_P1, regval1);
	rv |= PHY_WRITE(sc, MTETHPHY_PAGESEL, 0);
	if (rv != 0)
		DPRINT_DF(mtsc, INIT, "failed to access AUX_CSR_P1\n");
	else
		DPRINT_DF(mtsc, INIT, "AUX_CSR_P1 %04hx -> %04hx\n",
		    regval0, regval1);
}

int
mtethphy_sysctl_downshift(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	struct mtethphy_softc *mtsc =
	    (struct mtethphy_softc *)node.sysctl_data;
	struct mii_softc *sc = &mtsc->sc_mii;
	struct mii_data *mii = sc->mii_pdata;
	bool val = mtsc->sc_downshift;
	int rv;

	node.sysctl_data = &val;
	rv = sysctl_lookup(SYSCTLFN_CALL(&node));

	if ((rv != 0) || (newp == NULL))
		return rv;
	mtsc->sc_downshift = val;
	mii_lock(mii);
	mtethphy_downshift_control(mtsc);
	mii_unlock(mii);

	return 0;
}

void
mtethphy_mdi_control(struct mtethphy_softc *mtsc)
{
	struct mii_softc *sc = &mtsc->sc_mii;
	device_t dev = sc->mii_dev;
	int rv;

	KASSERT(mtsc->sc_hw_mdi_control <= MDIMDIX_MODE_MDIX);

	rv = MTEP_MMD_MODIFY(sc, MDIO_MMD_VND1, MTETHPHY_VND1_MDIMDIX,
	    MDIMDIX_MODE,
	    __SHIFTIN(mtsc->sc_hw_mdi_control, MDIMDIX_MODE));
	if (rv != 0)
		device_printf(dev, "failed to modify MTETHPHY_MDIMDIX\n");
}

/* Control MDI polarity. The value is ETHER_MDI_STAT_* */
int
mtethphy_sysctl_mdi_control(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	struct mtethphy_softc *mtsc =
	    (struct mtethphy_softc *)node.sysctl_data;
	struct mii_softc *sc = &mtsc->sc_mii;
	struct mii_data *mii = sc->mii_pdata;
	uint32_t val;
	int rv;

	val = mtethphy_hw_2_eth_mdi_ctrl(mtsc->sc_hw_mdi_control);
	node.sysctl_data = &val;
	rv = sysctl_lookup(SYSCTLFN_CALL(&node));

	if ((rv != 0) || (newp == NULL))
		return rv;
	if (val >= ETHER_MDI_CTRL_TYPES)
		return EINVAL;

	mii_lock(mii);
	mtsc->sc_hw_mdi_control = mtethphy_eth_mdi_ctrl_2_hw(val);
	mtethphy_mdi_control(mtsc);
	mii_unlock(mii);

	return rv;
}

int
mtethphy_sysctl_mdi_status(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	struct mtethphy_softc *mtsc =
	    (struct mtethphy_softc *)node.sysctl_data;
	uint32_t val;
	int rv;

	val = atomic_load_relaxed(&mtsc->sc_eth_mdi_status);
	node.sysctl_data = &val;
	rv = sysctl_lookup(SYSCTLFN_CALL(&node));

	return rv;
}

#if defined(MT2P5GPHY_DEBUG) || defined(MTGPHY_DEBUG)
int
mtethphy_sysctl_debug_flags(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	struct mtethphy_softc *mtsc =
	    (struct mtethphy_softc *)node.sysctl_data;
	u_int val = mtsc->sc_debug_flags;
	int rv;

	node.sysctl_data = &val;
	rv = sysctl_lookup(SYSCTLFN_CALL(&node));

	if ((rv != 0) || (newp == NULL))
		return rv;
	mtsc->sc_debug_flags = val;

	return 0;
}
#endif

int
mtethphy_sysctl_debug(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	struct mtethphy_softc *mtsc =
	    (struct mtethphy_softc *)node.sysctl_data;
	int val = 0;
	int rv;

	node.sysctl_data = &val;
	rv = sysctl_lookup(SYSCTLFN_CALL(&node));

	if ((rv != 0) || (newp == NULL))
		return rv;
	if (val == 1)
		mtethphy_dumpregs(mtsc, false); /* Use table */
	if (val == 2)
		mtethphy_dumpregs(mtsc, true);	/* Full */

	return 0;
}

static int
mtethphy_dumpreg_cl22(struct mii_softc *sc, uint16_t page, uint16_t reg)
{
	struct mii_data *mii = sc->mii_pdata;
	uint16_t val;
	int rv;

	mii_lock(mii);
	PHY_WRITE(sc, MTETHPHY_PAGESEL, page);
	rv = PHY_READ(sc, reg, &val);
	PHY_WRITE(sc, MTETHPHY_PAGESEL, 0);
	mii_unlock(mii);
	if (rv != 0) {
		printf("%04hx: NX\n", reg);
		return -1;
	}
	printf("%04hx: %04hx\n", reg, val);

	return 0;
}

static int
mtethphy_dumpreg_cl45_fromto(struct mii_softc *sc, uint16_t daddr,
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

void
mtethphy_dumpregs(struct mtethphy_softc *mtsc, bool full)
{
	struct mii_softc *sc = &mtsc->sc_mii;
	uint16_t page, reg;
	u_int i;

	/* Clause 22. Page from 0 to 3. */
	for (page = 0; page <= 3; page++) {
		printf("cl22 page %hu:\n", page);
		for (reg = 0; reg <= 0x1f; reg++)
			mtethphy_dumpreg_cl22(sc, page, reg);
	}

	/* Clause 45 */
	printf("cl45:\n");
	if (full) {
		for (i = 0; i < MDIO_NMMD; i++)
			mtethphy_dumpreg_cl45_fromto(sc, i, 0, 65535);
	} else {
		for (i = 0; i < mtsc->sc_mmdtbl_nent; i++)
			mtethphy_dumpreg_cl45_fromto(sc,
			    mtsc->sc_mmdtbl[i].daddr,
			    mtsc->sc_mmdtbl[i].from, mtsc->sc_mmdtbl[i].to);
	}
}

int
mtethphy_sysctl_reset(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	struct mtethphy_softc *mtsc =
	    (struct mtethphy_softc *)node.sysctl_data;
	struct mii_softc *sc = &mtsc->sc_mii;
	struct mii_data *mii = sc->mii_pdata;
	int val = 0;
	int rv;

	node.sysctl_data = &val;
	rv = sysctl_lookup(SYSCTLFN_CALL(&node));

	if ((rv != 0) || (newp == NULL))
		return rv;
	if (val == 1) {
		mii_lock(mii);
		PHY_RESET(sc);
		mii_unlock(mii);
	}

	return 0;
}
