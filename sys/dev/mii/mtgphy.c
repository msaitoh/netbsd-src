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
 * Driver for Mediatek 1G PHY.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD:$");

#ifdef _KERNEL_OPT
#include "opt_mii.h"
#include "opt_mtgphy.h"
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

#ifdef MTGPHY_DEBUG
#define MTETHPHY_DEBUG	/* Enable debug macros defined in mtethphy_debug.h */
#endif

#include <dev/mii/mtgphyreg.h>
#include <dev/mii/mtethphyreg.h>
#include <dev/mii/mtethphyvar.h>
#include <dev/mii/mtethphy_debug.h>

static int	mtgphymatch(device_t, cfdata_t, void *);
static void	mtgphyattach(device_t, device_t, void *);
static int	mtgphy_service(struct mii_softc *, struct mii_data *, int);
static void	mtgphy_status(struct mii_softc *);
static void	mtgphy_reset(struct mii_softc *);
static void	mtgphy_postreset(struct mii_softc *);
static void	mtgphy_downshift_status(struct mtethphy_softc *);
static void	mtgphy_calibration_rext(struct mtethphy_softc *,
    const uint32_t *);
static void	mtgphy_calibration_tx_offset(struct mtethphy_softc *,
    const uint32_t *);
static void	mtgphy_calibration_tx_amp(struct mtethphy_softc *,
    const uint32_t *);
static void	mtgphy_calibration_tx_r50(struct mtethphy_softc *,
    const uint32_t *);
static int	mtgphy_calibration_cycle(struct mtethphy_softc *, uint16_t,
    uint16_t, uint16_t, uint16_t);
static void	mtgphy_calibration_tx_vcm(struct mtethphy_softc *);
static void	mtgphy_calibration(struct mtethphy_softc *);
static void	mtgphy_sysctl_create(struct mtethphy_softc *);

CFATTACH_DECL_NEW(mtgphy, sizeof(struct mtethphy_softc),
    mtgphymatch, mtgphyattach, mii_phy_detach, mii_phy_activate);

static const struct mii_phy_funcs mtgphy_funcs = {
	mtgphy_service, mtgphy_status, mtgphy_reset,
};

static const struct mii_phydesc mtgphys[] = {
	MII_PHY_DESC(RALINK2, MT7988SW),
	MII_PHY_END,
};

#ifndef MTGPHY_DEBUG_FLAGS
#define MTGPHY_DEBUG_FLAGS	0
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
static struct mtethphy_mmds mtgphy_mmds[] = {
	{ 3, 0, 20 },	/* 802.3-2022 up to 2324 */
	{ 7, 0, 63 },	/* 802.3-2022 up to 527 */
#if 0 /* Enable the following entries if you'd like to get very long dump. */
	{ 30, 0, 1344 },
	{ 31, 0, 1312 },
#endif
};

struct mtethphy_init_table mtgphy_init_table[] = {
	/* Start of mt7531_phy_100m_eye_diag_setting(). */
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_TX_MLT3(0x0), 0x187) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_TX_MLT3(0x1), 0x1c9) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_TX_MLT3(0x2), 0x1c6) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_TX_MLT3(0x3), 0x182) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_TX_MLT3(0x4), 0x208) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_TX_MLT3(0x5), 0x205) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_TX_MLT3(0x6), 0x384) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_TX_MLT3(0x7), 0x3cb) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_TX_MLT3(0x8), 0x3c4) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_TX_MLT3(0x9), 0x30a) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_TX_MLT3(0xa), 0x00b) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_TX_MLT3(0xb), 0x002) },
	/* End of mt7531_phy_100m_eye_diag_setting(). */

	/* Start of mt7531_phy_setting(). */

	/* Select page 1. */
	{ GENTBL_CL22_WR(MTETHPHY_PAGESEL, MTETHPHY_EXTEND_1_PAGE) },

	{ GENTBL_CL22_SET(MTETHPHY_AUX_CSR_P1, AUX_CSR_P1_DSHIFT_EN) },

	/* Select debug page. */
	{ GENTBL_CL22_WR(MTETHPHY_PAGESEL, MTETHPHY_DEBUG_PAGE) },

	{ GENTBL_TKR_MOD(PMA, PMA, MTGPHY_TKR_PMA_0X17,
		    TKR_PMA_0X17_DSP_READY_TIME_SLAVE,
		    __SHIFTIN(0xc, TKR_PMA_0X17_DSP_READY_TIME_SLAVE)) },

	{ GENTBL_TKR_SET(PMA, PMA, MTGPHY_TKR_PMA_0X18,
		    TKR_PMA_0X18_RND_UPDATE) },

	/* Back to the standard page. */
	{ GENTBL_CL22_WR(MTETHPHY_PAGESEL, 0) },

	{ GENTBL_CL22_SET(MTGPHY_0X17, R0X17_LD_POWERSAVE) },

	{ GENTBL_CL45_MOD(VND1, MTGPHY_VND1_RX_ADC_RG7,
		    VND1_DA_AD_BIAS_LP,
		    __SHIFTIN(0x0, VND1_DA_AD_BIAS_LP)) },

	/* Select debug page. */
	{ GENTBL_CL22_WR(MTETHPHY_PAGESEL, MTETHPHY_DEBUG_PAGE) },

	{ GENTBL_TKR_WR(PMA, PMA, MTGPHY_TKR_PMA_0X01, 0x006fb90a) },
	{ GENTBL_TKR_WR(DSP, DSP, MTGPHY_TKR_DSP_0X06, 0x002ebaef) },

	/* Back to the standard page. */
	{ GENTBL_CL22_WR(MTETHPHY_PAGESEL, 0) },

	{ GENTBL_CL45_SET(VND1, MTGPHY_VND1_0X234, VND1_0X234_OPEN_LOOP) },

	{ GENTBL_CL22_SET(MII_ANAR, ANAR_PAUSE_ASYM) },

	/* End of mt7531_phy_setting(). */

	/* Start of mt7531_adjust_line_driving(). */

	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_RX_ADC_LDO_CTRL_2, 0x2222) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_RX_ADC_CTRL_3, 0x4444) },
	{ GENTBL_CL45_WR(VND2, MTGPHY_VND2_TXVLD_DA_0X271, 0x2ca5) },
	{ GENTBL_CL45_WR(VND2, MTGPHY_VND2_TXVLD_DA_0X272, 0x0c6b) },
	{ GENTBL_CL45_WR(VND2, MTGPHY_VND2_TXVLD_DA_0X273, 0x3000) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_FILTER_TX, 0x0002) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_0X41, 0x3333) },
	{ GENTBL_CL45_WR(VND2, MTGPHY_VND2_0X268, 0x0384) },
	{ GENTBL_CL45_WR(VND2, MTGPHY_VND2_0X269, 0x1114) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_0X13, 0x0404) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_0X14, 0x0404) },
	{ GENTBL_CL45_WR(VND2, MTGPHY_VND2_0X44, 0x00c0) },
	{ GENTBL_CL45_WR(VND2, MTGPHY_VND2_0X26A, 0x3333) },

	/* End of mt7531_adjust_line_driving(). */

	/* Start of mt7531_eee_setting(). */

	/*
	 * Clear any EEE advertisement bits.
	 * Note that it seems the chip reset value is all-0.
	 */
	{ GENTBL_CL45_WR(AN, MDIO_AN_EEEADVERT, 0) },

	{ GENTBL_CL45_CLR(VND1, MTGPHY_VND1_0X189,
		    VND1_0X189_CLR_SCRAMBLE_LOCK_EN) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_0X2D1, 0) },

	{ GENTBL_CL22_WR(MTETHPHY_PAGESEL, MTETHPHY_DEBUG_PAGE) },
	{ GENTBL_TKR_WR(DSP, DSP, 0x8, 0x1b) },
	{ GENTBL_TKR_WR(DSP, DSP, 0xf, 0) },
	{ GENTBL_TKR_WR(DSP, DSP, 0x10, 0x5000) },
	{ GENTBL_CL22_WR(MTETHPHY_PAGESEL, 0) },

	/* Threshold. */
	{ GENTBL_CL45_WR(VND1, 0x123, 0xffff) },

	/* Disable MCC? */
	{ GENTBL_CL45_WR(VND1, 0xa6, 0x0300) },

	/* End of mt7531_eee_setting(). */
};

struct mtethphy_init_table mtgphy_tune_table_mt7988[] = {
	/* From mt7988_phy_finetune(). */
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_TX_MLT3(0x0), 0x187) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_TX_MLT3(0x1), 0x1cd) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_TX_MLT3(0x2), 0x1c8) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_TX_MLT3(0x3), 0x182) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_TX_MLT3(0x4), 0x20d) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_TX_MLT3(0x5), 0x206) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_TX_MLT3(0x6), 0x384) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_TX_MLT3(0x7), 0x3d0) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_TX_MLT3(0x8), 0x3c6) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_TX_MLT3(0x9), 0x30a) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_TX_MLT3(0xa), 0x011) },
	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_TX_MLT3(0xb), 0x005) },

	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_FILTER_TX, 0x0005) },

	/* Select debug page. */
	{ GENTBL_CL22_WR(MTETHPHY_PAGESEL, MTETHPHY_DEBUG_PAGE) },

	{ GENTBL_TKR_MOD(PMA, PMA, MTGPHY_TKR_PMA_0X20,
		    TKR_PMA_0X20_SYNC_OFFSET,
		    __SHIFTIN(0x5, TKR_PMA_0X20_SYNC_OFFSET)) },

	{ GENTBL_TKR_MOD(PMA, PMA, MTGPHY_TKR_PMA_0X01,
		    TKR_PMA_0X01_TR_FIX_100KP | TKR_PMA_0X01_TR_FIX_100KF |
		    TKR_PMA_0X01_TR_FIX_1000KP | TKR_PMA_0X01_TR_FIX_1000KF,
		    __SHIFTIN(0x6, TKR_PMA_0X01_TR_FIX_100KP) |
		    __SHIFTIN(0x7, TKR_PMA_0X01_TR_FIX_100KF) |
		    __SHIFTIN(0x6, TKR_PMA_0X01_TR_FIX_1000KP) |
		    __SHIFTIN(0x7, TKR_PMA_0X01_TR_FIX_1000KF)) },

	{ GENTBL_TKR_MOD(ZERO, PMA, MTGPHY_TKR_ZERO_PMA_0X3C,
		    TKR_ZERO_PMA_0X3C_REMOTE_ACK_COUNT_LIMIT_CTRL,
		    __SHIFTIN(0x1,
			TKR_ZERO_PMA_0X3C_REMOTE_ACK_COUNT_LIMIT_CTRL)) },

	/* Back to the standard page. */
	{ GENTBL_CL22_WR(MTETHPHY_PAGESEL, 0) },

	{ GENTBL_CL45_MOD(VND1, MTGPHY_VND1_0X234,
		    VND1_0X234_LPF_AVERAGE | VND1_0X234_OPEN_LOOP,
		    __SHIFTIN(0xa, VND1_0X234_LPF_AVERAGE) |
		    VND1_0X234_OPEN_LOOP) },

	{ GENTBL_CL45_WR(VND1, MTGPHY_VND1_LPF_CNT, 0x03ff) },
};

struct mtethphy_init_table mtgphy_tune_table_common[] = {
	/* From mt798x_phy_common_finetune(). */

	/* Select debug page. */
	{ GENTBL_CL22_WR(MTETHPHY_PAGESEL, MTETHPHY_DEBUG_PAGE) },

	{ GENTBL_TKR_MOD(PMA, PMA, MTGPHY_TKR_PMA_0X17,
		    TKR_PMA_0X17_DSP_READY_TIME_SLAVE |
		    TKR_PMA_0X17_DSP_READY_TIME_MASTER,
		    __SHIFTIN(0x18, TKR_PMA_0X17_DSP_READY_TIME_SLAVE) |
		    __SHIFTIN(0x18, TKR_PMA_0X17_DSP_READY_TIME_MASTER)) },

	{ GENTBL_TKR_SET(PMA, PMA, MTGPHY_TKR_PMA_0X18,
		    TKR_PMA_0X18_RND_UPDATE) },

	{ GENTBL_TKR_MOD(ZERO, SEVEN, MTGPHY_TKR_ZERO_SEVEN_0X15,
		    TKR_ZERO_SEVEN_0X15_NORMAL_MSE_LOW_THRESH,
		    __SHIFTIN(0x55,
			TKR_ZERO_SEVEN_0X15_NORMAL_MSE_LOW_THRESH)) },

	{ GENTBL_TKR_MOD(DSP, DSP, MTGPHY_TKR_DSP_0X00,
		    TKR_DSP_0X00_FFE_UPDATE_GAIN_FORCE_VAL,
		    __SHIFTIN(0x4, TKR_DSP_0X00_FFE_UPDATE_GAIN_FORCE_VAL) |
		    TKR_DSP_0X00_FFE_UPDATE_GAIN_FORCE) },

	{ GENTBL_TKR_CLR(DSP, DSP, MTGPHY_TKR_DSP_0X03,
		    TKR_DSP_0X03_FREEZE) },

	{ GENTBL_TKR_MOD(DSP, DSP, MTGPHY_TKR_DSP_0X06,
		    TKR_DSP_0X06_100KP | TKR_DSP_0X06_100KF |
		    TKR_DSP_0X06_1000KP_MASTER | TKR_DSP_0X06_1000KF_MASTER |
		    TKR_DSP_0X06_1000KP_SLAVE | TKR_DSP_0X06_1000KF_SLAVE,
		    __SHIFTIN(0x5, TKR_DSP_0X06_100KP) |
		    __SHIFTIN(0x6, TKR_DSP_0X06_100KF) |
		    __SHIFTIN(0x5, TKR_DSP_0X06_1000KP_MASTER) |
		    __SHIFTIN(0x6, TKR_DSP_0X06_1000KF_MASTER) |
		    __SHIFTIN(0x5, TKR_DSP_0X06_1000KP_SLAVE) |
		    __SHIFTIN(0x6, TKR_DSP_0X06_1000KF_SLAVE)) },

	/* Back to the standard page. */
	{ GENTBL_CL22_WR(MTETHPHY_PAGESEL, 0) },

};

struct mtethphy_init_table mtgphy_init_table_eee[] = {
	/* From mt798x_phy_eee(). */

	{ GENTBL_CL45_MOD(VND1, MTGPHY_VND1_LPI_DSP_CTRL_SIGEN_TRESH,
		    VND1_LPI_DSP_CTRL_SIGEN_TRESH_LO |
		    VND1_LPI_DSP_CTRL_SIGEN_TRESH_HI,
		    __SHIFTIN(0x0, VND1_LPI_DSP_CTRL_SIGEN_TRESH_LO) |
		    __SHIFTIN(0x14, VND1_LPI_DSP_CTRL_SIGEN_TRESH_HI)) },

	{ GENTBL_CL45_MOD(VND1, MTGPHY_VND1_LPI_DSP_CTRL_MSE_TRESH,
		    VND1_LPI_DSP_CTRL_MSE_TRESH_HI,
		    __SHIFTIN(0xff, VND1_LPI_DSP_CTRL_MSE_TRESH_HI)) },

	{ GENTBL_CL45_CLR(VND1, MTGPHY_VND1_TESTMUX_ADC,
		    VND1_TESTMUX_ADC_TXEN_DIG) },

	{ GENTBL_CL45_SET(VND1, MTGPHY_VND1_0X19B, VND1_0X19B_BYPASS_LPI) },

	{ GENTBL_CL45_CLR(VND1, MTGPHY_VND1_0X234, VND1_0X234_EEE) },

	{ GENTBL_CL45_MOD(VND1, MTGPHY_VND1_0X238,
		    VND1_0X238_TX_TIMER | VND1_0X238_TX_EN,
		    __SHIFTIN(0x120, VND1_0X238_TX_TIMER)) },

	{ GENTBL_CL45_CLR(VND1, MTGPHY_VND1_0X239, VND1_0X239_TX_LOC_RCV) },

	{ GENTBL_CL45_MOD(VND1, MTGPHY_VND1_0X2C7,
		    VND1_0X2C7_GAIN_MIN | VND1_0X2C7_GAIN_MAX,
		    __SHIFTIN(0x13, VND1_0X2C7_GAIN_MIN) |
		    __SHIFTIN(0x8, VND1_0X2C7_GAIN_MAX)) },

	{ GENTBL_CL45_MOD(VND1, MTGPHY_VND1_0X2D1,
		    VND1_0X2D1_VCO_SLICER_THRESH,
		    VND1_0X2D1_VCO_EEE_STG0 | VND1_0X2D1_TR_READY |
		    VND1_0X2D1_SD_SLV_TR_SKIP |
		    __SHIFTIN(0x33, VND1_0X2D1_VCO_SLICER_THRESH)) },

	{ GENTBL_CL45_SET(VND1, MTGPHY_VND1_0X323,
		    VND1_0X323_EEE_WAKE_SLAVE | VND1_0X323_EEE_WAKE_MASTER) },

	{ GENTBL_CL45_MOD(VND1, MTGPHY_VND1_0X324,
		    VND1_0X324_SMI_DETCNT_MAX,
		    __SHIFTIN(0x3f, VND1_0X324_SMI_DETCNT_MAX) |
		    VND1_0X324_SMI_DET_MAX) },

	{ GENTBL_CL45_SET(VND1, MTGPHY_VND1_0X326,
		    VND1_0X326_TR_READY_SKIP | VND1_0X326_LPI_QUIT_WAIT |
		    VND1_0X326_TR_UPDATE_ENABLE | VND1_0X326_RST_RANDUPD_CNT |
		    VND1_0X326_LPI_MODE_SD) },

	/* Select the debug page. */
	{ GENTBL_CL22_WR(MTETHPHY_PAGESEL, MTETHPHY_DEBUG_PAGE) },

	{ GENTBL_TKR_CLR(DSP, DSP, MTGPHY_TKR_DSP_0X08,
		    TKR_DSP_0X08_EEE1K_SIGDET_DFE) },

	{ GENTBL_TKR_MOD(DSP, DSP, MTGPHY_TKR_DSP_0X0D,
		    TKR_DSP_0X0D_EEE1K_TKR_KF,
		    __SHIFTIN(0x2, TKR_DSP_0X0D_EEE1K_TKR_KF)) },

	{ GENTBL_TKR_MOD(DSP, DSP, MTGPHY_TKR_DSP_0X0F,
		    TKR_DSP_0X0F_SLAVE_TIMER_WAKETR |
		    TKR_DSP_0X0F_SLAVE_TIMER_REMTX,
		    __SHIFTIN(0x6, TKR_DSP_0X0F_SLAVE_TIMER_WAKETR) |
		    __SHIFTIN(0x14, TKR_DSP_0X0F_SLAVE_TIMER_REMTX)) },

	{ GENTBL_TKR_MOD(DSP, DSP, MTGPHY_TKR_DSP_0X10,
		    TKR_DSP_0X10_TIMER_WAKEINT,
		    __SHIFTIN(0x8, TKR_DSP_0X10_TIMER_WAKEINT)) },

	{ GENTBL_TKR_MOD(DSP, DSP, MTGPHY_TKR_DSP_0X14,
		    TKR_DSP_0X14_TIMER2_FREEZE,
		    __SHIFTIN(0x24a, TKR_DSP_0X14_TIMER2_FREEZE)) },

	{ GENTBL_TKR_MOD(DSP, DSP, MTGPHY_TKR_DSP_0X1C,
		    TKR_DSP_0X1C_EEE1K_TIMER_LPSYNC_UPDATE,
		    __SHIFTIN(0x10, TKR_DSP_0X1C_EEE1K_TIMER_LPSYNC_UPDATE)) },

	{ GENTBL_TKR_CLR(DSP, DSP, MTGPHY_TKR_DSP_0X25,
		    TKR_DSP_0X25_SLAVE_WAIT_DEFSIGDET) },

	{ GENTBL_TKR_MOD(PMA, PMA, MTGPHY_TKR_PMA_0X00,
		    TKR_PMA_0X00_DFE_TAIL_ENA_VGA_THRESH,
		    __SHIFTIN(0x1b, TKR_PMA_0X00_DFE_TAIL_ENA_VGA_THRESH)) },

	/* Select the extended page 3. */
	{ GENTBL_CL22_WR(MTETHPHY_PAGESEL, MTGPHY_PAGE_EXT_3) },

	{ GENTBL_CL22_MOD(MTGPHY_LPI_0X14,
		    LPI_0X14_TIMER_WAKE_1K,
		    __SHIFTIN(0x19c, LPI_0X14_TIMER_WAKE_1K)) },

	{ GENTBL_CL22_MOD(MTGPHY_LPI_0X1C,
		    LPI_0X1C_SMI_DETON_THRESH,
		    __SHIFTIN(0x0c, LPI_0X1C_SMI_DETON_THRESH)) },

	/* Back to the standard page. */
	{ GENTBL_CL22_WR(MTETHPHY_PAGESEL, 0) },

	{ GENTBL_CL45_MOD(VND1, MTGPHY_VND1_LPI_DSP_CTRL_MSE_TRESH,
		    VND1_LPI_DSP_CTRL_MSE_TRESH_HI,
		    __SHIFTIN(0xff, VND1_LPI_DSP_CTRL_MSE_TRESH_HI)) },
};

static int
mtgphymatch(device_t parent, cfdata_t match, void *aux)
{
	struct mii_attach_args *ma = aux;

	if (mii_phy_match(ma, mtgphys) != NULL)
		return 10;

	return 0;
}

static void
mtgphyattach(device_t parent, device_t self, void *aux)
{
	struct mtethphy_softc *mtsc = device_private(self);
	struct mii_softc *sc = &mtsc->sc_mii;
	struct mii_attach_args *ma = aux;
	struct mii_data *mii = ma->mii_data;
	const struct mii_phydesc *mpd;
	uint16_t regval0, regval1;
	int rv;

	mpd = mii_phy_match(ma, mtgphys);
	aprint_naive(": Media interface\n");
	aprint_normal(": %s, rev. %d\n", mpd->mpd_name, MII_REV(ma->mii_id2));

	sc->mii_dev = self;
	sc->mii_inst = mii->mii_instance;
	sc->mii_phy = ma->mii_phyno;
	sc->mii_mpd_oui = MII_OUI(ma->mii_id1, ma->mii_id2);
	sc->mii_mpd_model = MII_MODEL(ma->mii_id2);
	sc->mii_mpd_rev = MII_REV(ma->mii_id2);
	sc->mii_funcs = &mtgphy_funcs;
	sc->mii_pdata = mii;
	sc->mii_flags = ma->mii_flags;

	sc->mii_flags |= MIIF_HAVE_CL45 | MIIF_INDIRECT_CL45;

#ifdef MTGPHY_DEBUG
	/* Set debug flags. */
	mtsc->sc_debug_flags = MTGPHY_DEBUG_FLAGS;
#endif

	mii_lock(mii);

	mii_phy_reset(sc);

	PHY_READ(sc, MII_BMSR, &sc->mii_capabilities);
	sc->mii_capabilities &= ma->mii_capmask;
	if (sc->mii_capabilities & BMSR_EXTSTAT)
		PHY_READ(sc, MII_EXTSR, &sc->mii_extcapabilities);

	mdio_scanphy(sc);

	/* The PHY's MMD[01] don't have the device present field in reg. 8. */
	sc->mii_mdio_mmds |= __BIT(MDIO_MMD_VND1) | __BIT(MDIO_MMD_VND2);

	mdio_listmmds(sc);

	DPRINT_D(mtsc, INIT, "use init_table\n");
	mtethphy_reginit_from_table(mtsc,
	    mtgphy_init_table, __arraycount(mtgphy_init_table));

	rv = MTEP_MMD_MODIFY(sc, MDIO_MMD_VND1, MTGPHY_VND1_RX_ADC_RG7,
	    VND1_DA_AD_BIAS_LP,
	    __SHIFTIN(VND1_DA_AD_BIAS_LP_VAL, VND1_DA_AD_BIAS_LP));
	if (rv != 0)
		aprint_error_dev(self,
		    "failed to access MDIO_MMD_VND1 addr 0x%x\n",
			MTGPHY_VND1_RX_ADC_RG7);

	mii_unlock(mii);

	mtgphy_calibration(mtsc);

	/* Get boot strap information for the LED polarity. */
	prop_dictionary_t prop = device_properties(self);
	uint32_t trapbits = 0;
	bool reverse_led_polarity;

	prop_dictionary_get_uint32(prop, "trapbits", &trapbits);
	aprint_debug_dev(self, "trapbits = %08x", trapbits);
	/* Assume the unit numbers are equal to the port numbers. */
	reverse_led_polarity = ((trapbits & __BIT(device_unit(self))) != 0);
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
	 *    1    1    (not used (2.5G))
	 */

	/* LED0 */
	rv = mmd_read(sc, MDIO_MMD_VND2, MTETHPHY_VND2_LED0_ON, &regval0);
	regval1 = VND2_LED_ON_100 | VND2_LED_ON_10 | VND2_LED_ENABLE;
	if (reverse_led_polarity == 0)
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
	    VND2_LED_BLK_10TX | VND2_LED_BLK_10RX;
	rv |= mmd_write(sc, MDIO_MMD_VND2, MTETHPHY_VND2_LED0_BLK, regval1);
	if (rv != 0)
		aprint_error_dev(self, "failed to access LED0_BLK\n");
	else
		DPRINT_D(mtsc, INIT, "LED0_BLK %04hx -> %04hx\n",
		    regval0, regval1);

	/* LED1 */
	rv = mmd_read(sc, MDIO_MMD_VND2, MTETHPHY_VND2_LED1_ON, &regval0);
	regval1 = VND2_LED_ON_1000 | VND2_LED_ENABLE;
	if (reverse_led_polarity == 0)
		regval1 |= VND2_LED_ON_POLARITY;
	rv |= mmd_write(sc, MDIO_MMD_VND2, MTETHPHY_VND2_LED1_ON, regval1);
	if (rv != 0)
		aprint_error_dev(self, "failed to access LED1_ON\n");
	else
		DPRINT_D(mtsc, INIT, "LED1_ON %04hx -> %04hx\n",
		    regval0, regval1);

	/* LED1 blink */
	rv = mmd_read(sc, MDIO_MMD_VND2, MTETHPHY_VND2_LED1_BLK, &regval0);
	regval1 = VND2_LED_BLK_1000TX | VND2_LED_BLK_1000RX;
	rv |= mmd_write(sc, MDIO_MMD_VND2, MTETHPHY_VND2_LED1_BLK, regval1);
	if (rv != 0)
		aprint_error_dev(self, "failed to access LED1_BLK\n");
	else
		DPRINT_D(mtsc, INIT, "LED1_BLK %04hx -> %04hx\n",
		    regval0, regval1);

	DPRINT_D(mtsc, INIT, "use tune_table_mt7988\n");
	mtethphy_reginit_from_table(mtsc,
	    mtgphy_tune_table_mt7988, __arraycount(mtgphy_tune_table_mt7988));

	DPRINT_D(mtsc, INIT, "use tune_table_common\n");
	mtethphy_reginit_from_table(mtsc,
	    mtgphy_tune_table_common, __arraycount(mtgphy_tune_table_common));

	DPRINT_D(mtsc, INIT, "use init_table_eee\n");
	mtethphy_reginit_from_table(mtsc,
	    mtgphy_init_table_eee, __arraycount(mtgphy_init_table_eee));

	/* Downshift. */
	rv = PHY_WRITE(sc, MTETHPHY_PAGESEL, MTETHPHY_EXTEND_1_PAGE);
	rv |= PHY_READ(sc, MTETHPHY_AUX_CSR_P1, &regval0);
	rv |= PHY_WRITE(sc, MTETHPHY_PAGESEL, 0);
	if (rv == 0) {
		mtsc->sc_dshift_traincycle =
		    __SHIFTOUT(regval0, AUX_CSR_P1_DSHIFT_TRAINCYCLE_1GPHY) +
		    AUX_CSR_P1_DSHIFT_TRAINCYCLE_1GPHY_OFFSET;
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
	mtethphy_mdi_control(mtsc);

	/* Set the default values. */
	mtgphy_postreset(sc);

	mii_unlock(mii);

	mii_phy_add_media(sc);

	/*
	 * Calculate the max wait time for autonegotiation with downshift.
	 * This chip doesn't go down to 10Mbps.
	 * 1Gbps -> 100Mbps.
	 */
	u_int trainadd;

	/* The max time with downshift(1 training cycle each). */
	sc->mii_anegticks = MII_ANEGTICKS_GIGE + MII_ANEGTICKS;

	/* Calculate additional time based on sc_dshift_traincycle. */
	trainadd = ETHER_LINK_FAIL_INHIBIT_TIMER_MAX_1G *
	    (mtsc->sc_dshift_traincycle - 1);
	DPRINT_D(mtsc, INIT, "extra train time: %u ms\n", trainadd);
	trainadd = roundup(trainadd, 1000) / 1000;
	DPRINT_D(mtsc, INIT, "extra train time: %u s\n", trainadd);
	sc->mii_anegticks += trainadd;
	aprint_normal_dev(self, "anegticks: %u\n", sc->mii_anegticks);

	mii_aprint_flags(sc);

	/* Sysctl related. */
	mtsc->sc_mmdtbl = &mtgphy_mmds[0];
	mtsc->sc_mmdtbl_nent = __arraycount(mtgphy_mmds);
	mtgphy_sysctl_create(mtsc);
}

static int
mtgphy_service(struct mii_softc *sc, struct mii_data *mii, int cmd)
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
			/*
			 * Set both PDOWN and ISO at one time to avoid flapping
			 * the link.
			 */
			reg |= (BMCR_PDOWN | BMCR_ISO);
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

/*
 * Media status subroutine.  If a PHY driver does media detection simply
 * by decoding the NWay autonegotiation, use this routine.
 */
void
mtgphy_status(struct mii_softc *sc)
{
	struct mtethphy_softc *mtsc = (struct mtethphy_softc *)sc;
	struct mii_data *mii = sc->mii_pdata;
	struct ifmedia_entry *ife = mii->mii_media.ifm_cur;
	device_t dev = sc->mii_dev;
	uint16_t bmsr, bmcr, gtsr, lstat;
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
		switch (__SHIFTOUT(auxcsr, AUX_CSR_SPEED_1GPHY)) {
		case AUX_CSR_SPEED_10M:
			mii->mii_media_active |= IFM_10_T;
			break;
		case AUX_CSR_SPEED_100M:
			mii->mii_media_active |= IFM_100_TX;
			break;
		case AUX_CSR_SPEED_1G:
			mii->mii_media_active |= IFM_1000_T;
			break;
		default:
			device_printf(dev,
			    "Unknown speed (AUX_CSR=%04hx, speed=%04hx)\n",
			    auxcsr,
			    (uint16_t)__SHIFTOUT(auxcsr, AUX_CSR_SPEED_1GPHY));
		}
		rv = mmd_read(sc, MDIO_MMD_VND1, MTETHPHY_VND1_LSTAT,
		    &lstat);
		if (rv == 0) {
			if (lstat & VND1_LSTAT_FDX)
				mii->mii_media_active |=
				    mii_phy_flowstatus(sc) | IFM_FDX;
			else
				mii->mii_media_active |= IFM_HDX;

			mdi_status = MTETHPHY_LSTAT_2_ETHER_MDI_STAT(lstat);
			DPRINT_D(mtsc, STAT, "VND1_LSTAT=%04hx %s\n", lstat,
			    (lstat & VND1_LSTAT_MDIX) ? "MDI-X" : "MDI");
		} else
			device_printf(dev,
			    "failed to read VND1_LSTAT(%d)\n", rv);

		PHY_READ(sc, MII_GTSR, &gtsr);
		if ((IFM_SUBTYPE(mii->mii_media_active) == IFM_1000_T) &&
		    (gtsr & GTSR_MS_RES))
			mii->mii_media_active |= IFM_ETH_MASTER;

		mtgphy_downshift_status(mtsc);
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
	}

update_mdi_status:
	/* It's referenced in mtethphy_sysctl_mdi_status(). */
	atomic_store_relaxed(&mtsc->sc_eth_mdi_status, mdi_status);
}

void
mtgphy_reset(struct mii_softc *sc)
{
#ifdef MTGPHY_DEBUG
	struct mtethphy_softc *mtsc = (struct mtethphy_softc *)sc;
#endif

	DPRINT_DF(mtsc, INIT, "called\n");
	mii_phy_reset(sc);

	mtgphy_postreset(sc);
}

/*
 * Add some code into this function if you'd like to change the default
 * behavior.
 */
void
mtgphy_postreset(struct mii_softc *sc)
{
#ifdef MTGPHY_DEBUG
	struct mtethphy_softc *mtsc = (struct mtethphy_softc *)sc;
#endif
	int rv;

	DPRINT_DF(mtsc, INIT, "called\n");

	/*
	 * When 1G PHY is reset, unlike 2.5G PHY, the auto MDI/MDI-X
	 * and downshift settings are not changed to the default value.
	 */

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
}

/* Set downshift status into mii->mii_media_active. */
void
mtgphy_downshift_status(struct mtethphy_softc *mtsc)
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

	rv = PHY_READ(sc, MTETHPHY_AUX_CSR_P1, &dshift);
	if (rv != 0) {
		device_printf(dev,
		    "failed to read MTETHPHY_AUX_CSR_P1(rv=%d)\n", rv);
		return;
	}
#if 0 /* NOTYET */
	if ((dshift & AUX_CSR_P1_DSHIFT_STAT_DOWNTO100M) != 0)
		mii->mii_media_active |= IFM_ETH_DOWNSHIFT;
#endif

	rv = PHY_WRITE(sc, MTETHPHY_PAGESEL, 0);
	if (rv != 0) {
		device_printf(dev,
		    "failed to back to page 0(rv=%d)\n", rv);
		return;
	}
	DPRINT_D(mtsc, STAT, "AUX_CSR_P1=%04hx\n", dshift);
}
/* rext_cal_efuse() on Linux. */
static void
mtgphy_calibration_rext(struct mtethphy_softc *mtsc, const uint32_t *caldata)
{
	struct mii_softc *sc = &mtsc->sc_mii;
	struct mii_data *mii = sc->mii_pdata;
	uint16_t val;

	DPRINT_DF(mtsc, INIT, "called\n");

	mii_lock(mii);

	/*
	 * GENMODIFY()
	 *
	 * Replace dev_regmask field of MTGPHY_dev_reg with
	 * MTGPHY_CALDATA_calfield in caldata[3].
	 *
	 * arguments:
	 *   dev:	MDIO_MMD_+dev
	 *   reg:	MTGPHY_+dev+_+reg
	 *   regmask:	dev+_+regmask
	 *   calfield:	MTGPHY_CALDATA_+calfield
	 */
#define GENMODIFY(dev, reg, regmask, calfield)				    \
	val = __SHIFTOUT(caldata[3], MTGPHY_CALDATA_ ##calfield);	    \
	MTEP_MMD_MODIFY2(sc, MDIO_MMD_ ## dev ,				    \
	    MTGPHY_ ## dev ## _ ## reg ,				    \
	    dev ## _ ## regmask,					    \
	    __SHIFTIN(val, dev ## _ ## regmask), "MTGPHY_" #dev "_" #reg)

	GENMODIFY(VND1, RG_ANA_CAL_RG5, RG_REXT_TRIM, RG_REXT_TRIM);
	GENMODIFY(VND2, RG_BG_RASEL, BG_RASEL, RG_BG_RASEL);

#undef GENMODIFY

	mii_unlock(mii);
}

/* tx_offset_cal_efuse() on Linux. */
static void
mtgphy_calibration_tx_offset(struct mtethphy_softc *mtsc,
    const uint32_t *caldata)
{
	struct mii_softc *sc = &mtsc->sc_mii;
	struct mii_data *mii = sc->mii_pdata;
	uint16_t val;

	DPRINT_DF(mtsc, INIT, "called\n");

	mii_lock(mii);

	/*
	 * GENMODIFY()
	 *
	 * Replace dev_regmask field of MTGPHY_dev_reg with
	 * MTGPHY_CALDATA_calfield in caldata[caloff].
	 *
	 * arguments:
	 *   dev:	MDIO_MMD_+dev
	 *   reg:	MTGPHY_+dev+_RG_CR_+reg
	 *   regmask:	dev+_+regmask
	 *   caloff:	caldata[caloff]
	 *   calfield:	MTGPHY_CALDATA_+calfield
	 */
#define GENMODIFY(dev, reg, regmask, caloff, calfield)			    \
	val = __SHIFTOUT(caldata[(caloff)], MTGPHY_CALDATA_ ##calfield);    \
	MTEP_MMD_MODIFY2(sc, MDIO_MMD_ ## dev ,				    \
	    MTGPHY_ ## dev ## _RG_CR_ ## reg ,				    \
	    dev ## _ ## regmask,					    \
	    __SHIFTIN(val, dev ## _ ## regmask), "MTGPHY_" #dev "_" #reg)

	GENMODIFY(VND1, TX_AMP_OFF_AB, CR_TX_AMP_OFF_A, 0, TX_AMP_OFFSET_A);
	GENMODIFY(VND1, TX_AMP_OFF_AB, CR_TX_AMP_OFF_B, 1, TX_AMP_OFFSET_B);
	GENMODIFY(VND1, TX_AMP_OFF_CD, CR_TX_AMP_OFF_C, 1, TX_AMP_OFFSET_C);
	GENMODIFY(VND1, TX_AMP_OFF_CD, CR_TX_AMP_OFF_D, 1, TX_AMP_OFFSET_D);

#undef GENMODIFY

	mii_unlock(mii);
}

#define TX_AMP_NTYPES	4	/* GBE, TBT, HBT and TST */
#define TX_AMP_NBIAS	(4 * TX_AMP_NTYPES) /* 4 pairs 4 types each */
const uint16_t mtgphy_tx_amp_bias_7988[TX_AMP_NBIAS] = {
	10, 6, 6, 10,	/* Pair A */
	10, 6, 6, 10,	/* Pair B */
	10, 6, 6, 10,	/* Pair C */
	10, 6, 6, 10	/* Pair D */
};

/* tx_amp_cal_efuse() on Linux. */
static void
mtgphy_calibration_tx_amp(struct mtethphy_softc *mtsc, const uint32_t *caldata)
{
	struct mii_softc *sc = &mtsc->sc_mii;
	struct mii_data *mii = sc->mii_pdata;
	uint16_t tx_amp_cal[4];	/* For four pairs. */
	uint16_t val[TX_AMP_NBIAS];

	DPRINT_DF(mtsc, INIT, "called\n");

	tx_amp_cal[0] = __SHIFTOUT(caldata[0], MTGPHY_CALDATA_TX_I2MPB_A);
	tx_amp_cal[1] = __SHIFTOUT(caldata[0], MTGPHY_CALDATA_TX_I2MPB_B);
	tx_amp_cal[2] = __SHIFTOUT(caldata[0], MTGPHY_CALDATA_TX_I2MPB_C);
	tx_amp_cal[3] = __SHIFTOUT(caldata[0], MTGPHY_CALDATA_TX_I2MPB_D);

	for (u_int i = 0; i < TX_AMP_NBIAS; i++) {
		u_int pair = i / TX_AMP_NTYPES;

		val[i] = tx_amp_cal[pair] + mtgphy_tx_amp_bias_7988[i];

		/* Check A, B and C but not D. */
		if ((i < 12) && (val[i] > 63)) {
			/*
			 * Not only update val[i], but also update
			 * tx_amp_cal[pair] which is commonly used by the
			 * pair, too.
			 *
			 * The bias value of the first type (GBE) is the
			 * largest among the four types. Therefore, overflow
			 * will not occur for the first time in the second or
			 * later types, so it's not required to recalculate
			 * the already computed val[i];
			 */
			val[i] = tx_amp_cal[pair] = 63;
		}

		DPRINT_DF(mtsc, INIT,
		    "TX_AMP i=%2u, pair=%u, tx_amp_cal=%2hu, "
		    "tx_amp_bias=%2hu, total=%2hu, final=%hu\n",
		    i, pair, tx_amp_cal[pair], mtgphy_tx_amp_bias_7988[i],
		    tx_amp_cal[pair] + mtgphy_tx_amp_bias_7988[i], val[i]);
	}

	for (u_int i = 0; i < TX_AMP_NBIAS; i++) {
		DPRINT_DF(mtsc, INIT, "TX_AMP %2u (port=%d) val[%2i] = %d\n",
		    i, sc->mii_phy, i, val[i]);
	}
	mii_lock(mii);

	/*
	 * GENMODIFY()
	 *
	 * Replace dev_regmask field of MTGPHY_dev_reg with
	 * calibration data saved in val[valoff].
	 *
	 * arguments:
	 *   dev:	MDIO_MMD_+dev
	 *   reg:	MTGPHY_+dev+_+reg
	 *   regmask:	dev+_+regmask
	 *   valoff:	val[valoff]
	 */
#define GENMODIFY(dev, reg, regmask, valoff)				\
	MTEP_MMD_MODIFY2(sc, MDIO_MMD_ ## dev ,				\
	    MTGPHY_ ## dev ## _ ## reg ,				\
	    dev ## _ ## regmask,					\
	    __SHIFTIN(val[(valoff)], dev ## _ ## regmask),		\
	    "MTGPHY_" #dev "_" #reg)

	/* For pair A. It's different from other pairs. */
	GENMODIFY(VND1, TXVLD_DA_RG, DA_TX_I2MPB_A_GBE, 0);
	GENMODIFY(VND1, TXVLD_DA_RG, DA_TX_I2MPB_A_TBT, 1);
	GENMODIFY(VND1, I2MPB_TEST_MODE_A2, DA_TX_I2MPB_A_HBT, 2);
	GENMODIFY(VND1, I2MPB_TEST_MODE_A2, DA_TX_I2MPB_A_TST, 3);

	/* For pair B, C and D. */
	GENMODIFY(VND1, I2MPB_TEST_MODE_B1, DA_TX_I2MPB_1_GBE, 4);
	GENMODIFY(VND1, I2MPB_TEST_MODE_B1, DA_TX_I2MPB_1_TBT, 5);
	GENMODIFY(VND1, I2MPB_TEST_MODE_B2, DA_TX_I2MPB_2_HBT, 6);
	GENMODIFY(VND1, I2MPB_TEST_MODE_B2, DA_TX_I2MPB_2_TST, 7);

	GENMODIFY(VND1, I2MPB_TEST_MODE_C1, DA_TX_I2MPB_1_GBE, 8);
	GENMODIFY(VND1, I2MPB_TEST_MODE_C1, DA_TX_I2MPB_1_TBT, 9);
	GENMODIFY(VND1, I2MPB_TEST_MODE_C2, DA_TX_I2MPB_2_HBT, 10);
	GENMODIFY(VND1, I2MPB_TEST_MODE_C2, DA_TX_I2MPB_2_TST, 11);

	GENMODIFY(VND1, I2MPB_TEST_MODE_D1, DA_TX_I2MPB_1_GBE, 12);
	GENMODIFY(VND1, I2MPB_TEST_MODE_D1, DA_TX_I2MPB_1_TBT, 13);
	GENMODIFY(VND1, I2MPB_TEST_MODE_D2, DA_TX_I2MPB_2_HBT, 14);
	GENMODIFY(VND1, I2MPB_TEST_MODE_D2, DA_TX_I2MPB_2_TST, 15);

#undef GENMODIFY

	mii_unlock(mii);
}

/* tx_r50_cal_efuse() on Linux. */
static void
mtgphy_calibration_tx_r50(struct mtethphy_softc *mtsc,
    const uint32_t *caldata)
{
	struct mii_softc *sc = &mtsc->sc_mii;
	struct mii_data *mii = sc->mii_pdata;
	uint16_t val;

	DPRINT_DF(mtsc, INIT, "called\n");

	mii_lock(mii);

	/*
	 * GENWRITE()
	 *
	 * Write MTGPHY_dev_reg with MTGPHY_CALDATA_calfield in
	 * caldata[caloff].
	 *
	 * arguments:
	 *   dev:	MDIO_MMD_+dev
	 *   reg:	MTGPHY_+dev+_+reg
	 *   caloff:	caldata[caloff]
	 *   calfield:	MTGPHY_CALDATA_+calfield
	 */
#define GENWRITE(dev, reg, caloff, calfield)				    \
	val = __SHIFTOUT(caldata[caloff], MTGPHY_CALDATA_ ##calfield);	    \
	/* On MT7988, decrease 1 from the calibration value. */		    \
	if (val >= 1)							    \
		val -= 1;						    \
	/* The value to be written to the register is from 0 to 63. */	    \
	if (val > 63)							    \
		val = 63;						    \
	MTEP_MMD_MODIFY2(sc, MDIO_MMD_ ## dev ,				    \
	    MTGPHY_ ## dev ## _ ## reg ,				    \
	    __BITS(15, 0),						    \
	    ((val << 8) | val), "MTGPHY_" #dev "_" #reg)

	GENWRITE(VND1, DA_TX_R50_A, 1, TX_R50_A);
	GENWRITE(VND1, DA_TX_R50_B, 1, TX_R50_B);
	GENWRITE(VND1, DA_TX_R50_C, 2, TX_R50_C);
	GENWRITE(VND1, DA_TX_R50_D, 2, TX_R50_D);

#undef GENWRITE

	mii_unlock(mii);
}

/*
 * Run one calibration cycle and return the result value.
 * Return -1 on error.
 */
static int
mtgphy_calibration_cycle(struct mtethphy_softc *mtsc, uint16_t daddr,
    uint16_t reg, uint16_t mask, uint16_t calval)
{
	struct mii_softc *sc = &mtsc->sc_mii;
	device_t dev = sc->mii_dev;
	uint16_t val;
	int timeout = 500;
	int rv = 0;

	MTEP_MMD_MODIFY(sc, daddr, reg, mask, calval);

	/* Start calibration. */
	MTEP_MMD_SETBITS(sc, MDIO_MMD_VND1, MTGPHY_VND1_RG_AD_CALIN,
	    VND1_AD_CALIN);

	while (timeout >= 0) {
		rv = mmd_read(sc, MDIO_MMD_VND1, MTGPHY_VND1_RG_AD_CAL_CLK,
		    &val);
		if (rv != 0) {
			aprint_error_dev(dev,
			    "mmd_read(0x%hx, %0xhx) failed(rv=%d)\n",
			    daddr, reg, rv);
			return -1;
		}
		if ((val & VND1_AD_CAL_CLK) != 0)
			break;

		delay(20);
		timeout -= 20;
	}

	DPRINT_DF(mtsc, INIT, "timeout=%d\n", timeout);
	if (timeout < 0) {
		aprint_error_dev(dev, "%s: timed out\n", __func__);
		return -1;
	}

	/* Stop calibration. */
	MTEP_MMD_CLRBITS(sc, MDIO_MMD_VND1, MTGPHY_VND1_RG_AD_CALIN,
	    VND1_AD_CALIN);

	/* Get the result. */
	mmd_read(sc, MDIO_MMD_VND1, MTGPHY_VND1_RG_AD_CAL_COMP, &val);
	rv = __SHIFTOUT(val, VND1_AD_CAL_COMP_VAL);
	DPRINT_DF(mtsc, INIT, "calval=%04hx, RG_AD_CAL_COMP=%04hx, rv=%d\n",
	    calval, val, rv);

	return rv;
}

static inline int
mtgphy_calibration_cycle_rx_adc_rg9(struct mtethphy_softc *mtsc,
    uint16_t value)
{
	int rv;

	rv = mtgphy_calibration_cycle(mtsc, MDIO_MMD_VND1,
	    MTGPHY_VND1_RX_ADC_RG9,
	    VND1_DA_RX_PSBN_TBT | VND1_DA_RX_PSBN_HBT |
	    VND1_DA_RX_PSBN_GBE | VND1_DA_RX_PSBN_LP,
	    __SHIFTIN(value, VND1_DA_RX_PSBN_TBT) |
	    __SHIFTIN(value, VND1_DA_RX_PSBN_HBT) |
	    __SHIFTIN(value, VND1_DA_RX_PSBN_GBE) |
	    __SHIFTIN(value, VND1_DA_RX_PSBN_LP));

	return rv;
}

/*
 * tx_vcm_cal_sw() on Linux.
 *
 * This function supports only pair A.
 */
static void
mtgphy_calibration_tx_vcm(struct mtethphy_softc *mtsc)
{
	struct mii_softc *sc = &mtsc->sc_mii;
	struct mii_data *mii = sc->mii_pdata;
	device_t dev = sc->mii_dev;
	int rv = 0;

	DPRINT_DF(mtsc, INIT, "called\n");

	mii_lock(mii);

	MTEP_MMD_SETBITS(sc, MDIO_MMD_VND1, MTGPHY_VND1_RG_ANA_CAL_RG0,
	    VND1_RG_ANA_CALEN);
	MTEP_MMD_CLRBITS(sc, MDIO_MMD_VND1, MTGPHY_VND1_RG_ANA_CAL_RG0,
	    VND1_RG_CAL_CKINV);

	MTEP_MMD_SETBITS(sc, MDIO_MMD_VND1, MTGPHY_VND1_RG_ANA_CAL_RG1,
	    VND1_RG_TXVOS_CALEN);

	/* Only for pair A. */
	MTEP_MMD_CLRBITS(sc, MDIO_MMD_VND1, MTGPHY_VND1_RG_DASN_DAC_IN0_A,
	    VND1_DASN_DAC_IN0);
	MTEP_MMD_CLRBITS(sc, MDIO_MMD_VND1, MTGPHY_VND1_RG_DASN_DAC_IN1_A,
	    VND1_DASN_DAC_IN1);
	MTEP_MMD_SETBITS(sc, MDIO_MMD_VND1, MTGPHY_VND1_RG_ANA_CAL_RG0,
	    VND1_RG_ZCALEN_A);

	uint8_t idx_lo = MTGPHY_TXRESERVE_MIN;
	uint8_t idx_hi = MTGPHY_TXRESERVE_MAX;
	uint8_t rv_hi = 0;
	uint8_t rv_lo = 0;

	while ((idx_hi - idx_lo) > 1){
		DPRINT_DF(mtsc, INIT, "idx_lo = %hhx, idx_hi = %hhx\n",
		    idx_lo, idx_hi);

		uint8_t txrsv = ((idx_lo + idx_hi) + 1) / 2;

		DPRINT_DF(mtsc, INIT, "txrsv = 0x%hhx\n", txrsv);
		rv = mtgphy_calibration_cycle_rx_adc_rg9(mtsc, txrsv);
		if (rv == 1) {
			idx_hi = txrsv;
			rv_hi = rv;
		} else if (rv == 0) {
			idx_lo = txrsv;
			rv_lo = rv;
		} else {
			aprint_error_dev(dev,
			    "%s: calibration_cycle() rv = %d\n", __func__, rv);
			goto finish;
		}
	}

	DPRINT_DF(mtsc, INIT, "loop end. idx_lo = %hhx, idx_hi = %hhx\n",
	    idx_lo, idx_hi);
	if (idx_lo == MTGPHY_TXRESERVE_MIN) {
		rv_lo = mtgphy_calibration_cycle_rx_adc_rg9(mtsc, idx_lo);
		rv = rv_lo;
		DPRINT_DF(mtsc, INIT, "MIN. rv_lo = %hhx\n", rv_lo);
	} else if (idx_hi == MTGPHY_TXRESERVE_MAX) {
		rv_hi = mtgphy_calibration_cycle_rx_adc_rg9(mtsc, idx_hi);
		rv = rv_hi;
		DPRINT_DF(mtsc, INIT, "MAX. rv_hi = %hhx\n", rv_hi);
	}
	DPRINT_DF(mtsc, INIT, "rv = %d, rv_lo = %hhx, rv_hi = %hhx\n",
	    rv, rv_lo, rv_hi);
	if (rv < 0)
		goto finish;

	rv = rv_hi - rv_lo;
	if (rv == 1) {
		/* Use idx_hi. */
		rv = 0;
		mtgphy_calibration_cycle_rx_adc_rg9(mtsc, idx_hi);
		aprint_verbose_dev(dev, "TX-VCM result 0x%hhx\n", idx_hi);
	} else if ((idx_lo == MTGPHY_TXRESERVE_MIN) &&
	    (rv_hi == 1) && (rv_lo == 1)) {
		/* Use idx_lo. */
		rv = 0;
		mtgphy_calibration_cycle_rx_adc_rg9(mtsc, idx_lo);
		aprint_verbose_dev(dev,
		    "TX-VCM low margin (0x%hhx)\n", idx_lo);
	} else if ((idx_hi == MTGPHY_TXRESERVE_MAX) &&
	    (rv_hi == 0) && (rv_lo == 0)) {
		rv = 0;
		aprint_verbose_dev(dev,
		    "TX-VCM high margin (0x%hhx)\n", idx_hi);
	} else {
		aprint_error_dev(dev, "TX-VCM calibration failed\n");
		rv = EIO;
	}
finish:
	MTEP_MMD_CLRBITS(sc, MDIO_MMD_VND1, MTGPHY_VND1_RG_ANA_CAL_RG0,
	    VND1_RG_ANA_CALEN);
	MTEP_MMD_CLRBITS(sc, MDIO_MMD_VND1, MTGPHY_VND1_RG_ANA_CAL_RG1,
	    VND1_RG_TXVOS_CALEN);

	MTEP_MMD_CLRBITS(sc, MDIO_MMD_VND1, MTGPHY_VND1_RG_ANA_CAL_RG0,
	    VND1_RG_ZCALEN_A);
	/* Clear pair B..D, too. Just in case. */
	MTEP_MMD_CLRBITS(sc, MDIO_MMD_VND1, MTGPHY_VND1_RG_ANA_CAL_RG1,
	    VND1_RG_ZCALEN_B | VND1_RG_ZCALEN_C | VND1_RG_ZCALEN_D);

	mii_unlock(mii);
}

static void
mtgphy_calibration(struct mtethphy_softc *mtsc)
{
	struct mii_softc *sc = &mtsc->sc_mii;
	device_t dev = sc->mii_dev;
	prop_dictionary_t prop = device_properties(dev);
	const void *datap;
	const uint32_t *caldata;
	size_t len;
	bool rv;

	rv = prop_dictionary_get_data(prop, "phy-cal-data", &datap, &len);
	if (rv == false) {
		aprint_error_dev(dev, "failed to get phy-cal-data property\n");
		return;
	}
	KASSERT(len == (MTGPHY_CALDATA_LEN * sizeof(uint32_t)));
	caldata = datap;

	DPRINT_DF(mtsc, INIT,
	    "calibration data: 0x%08x 0x%08x 0x%08x 0x%08x\n",
	    caldata[0], caldata[1], caldata[2], caldata[3]);

	mtgphy_calibration_rext(mtsc, caldata);

	mtgphy_calibration_tx_offset(mtsc, caldata);

	mtgphy_calibration_tx_amp(mtsc, caldata);

	mtgphy_calibration_tx_r50(mtsc, caldata);

	mtgphy_calibration_tx_vcm(mtsc);
}

static void
mtgphy_sysctl_create(struct mtethphy_softc *mtsc)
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
#ifdef MTGPHY_DEBUG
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
