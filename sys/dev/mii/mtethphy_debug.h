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

#ifndef _DEV_MII_MTETHPHY_DEBUG_H_
#define	 _DEV_MII_MTETHPHY_DEBUG_H_

#ifdef MTETHPHY_DEBUG

#define MTETHPHY_DEBUG_INIT		  __BIT(0)
#define MTETHPHY_DEBUG_STAT		  __BIT(1)
#define MTETHPHY_DEBUG_REREAD_AFTER_WRITE __BIT(2)

#define MTETHPHY_DEBUG_INIT_OR_STAT	(MTETHPHY_DEBUG_INIT |	\
					 MTETHPHY_DEBUG_STAT)

#define MTETHPHY_PRINT_RW_ON_MODIFY	1

/*
 * DPRINT*() macros.
 * _F:     Prepend the function name.
 * _D:     Prepend device name using with device_xname().
 */
#define	DPRINT(mtsc, flags, fmt, args...)				\
	do {								\
		if ((mtsc)->sc_debug_flags & MTETHPHY_DEBUG_ ##flags)	\
			printf(fmt, ##args);				\
	} while (0)
#define	DPRINT_F(mtsc, flags, fmt, args...)				\
	do {								\
		if ((mtsc)->sc_debug_flags & MTETHPHY_DEBUG_ ##flags)	\
			printf("%s: " fmt, __func__, ##args);		\
	} while (0)
#define	DPRINT_D(mtsc, flags, fmt, args...)				\
	do {								\
		if ((mtsc)->sc_debug_flags & MTETHPHY_DEBUG_ ##flags)	\
			device_printf((mtsc)->sc_mii.mii_dev,		\
			    fmt, ##args);				\
	} while (0)
#define	DPRINT_DF(mtsc, flags, fmt, args...)				\
	do {								\
		if ((mtsc)->sc_debug_flags & MTETHPHY_DEBUG_ ##flags)	\
			device_printf((mtsc)->sc_mii.mii_dev,		\
			    "%s: " fmt, __func__, ##args);		\
	} while (0)

/*
 * MTEP_MMD_*() use DPRINT*().
 * If the 'r' argument can be used as the string of the register name, use
 * use non-2 macros, otherwise use MTEP_MMD_*2().
 */
#define MTEP_MMD_MODIFY(sc, d, r, c, s)					\
	mtep_mmd_modify_withdprint(sc, d, r, c, s, #r)
#define MTEP_MMD_MODIFY2(sc, d, r, c, s, n)				\
	mtep_mmd_modify_withdprint(sc, d, r, c, s, n)
#define MTEP_MMD_SETBITS(sc, d, r, s)					\
	mtep_mmd_modify_withdprint(sc, d, r, 0, s, #r)
#define MTEP_MMD_SETBITS2(sc, d, r, s, n)				\
	mtep_mmd_modify_withdprint(sc, d, r, 0, s, n)
#define MTEP_MMD_CLRBITS(sc, d, r, c)					\
	mtep_mmd_modify_withdprint(sc, d, r, c, 0, #r)
#define MTEP_MMD_CLRBITS2(sc, d, r, c, n)				\
	mtep_mmd_modify_withdprint(sc, d, r, c, 0, n)

static inline int
mtep_mmd_modify_withdprint(struct mii_softc *sc, uint16_t daddr,
    uint16_t regnum, uint16_t clr, uint16_t set, const char *regname)
{
	struct mtethphy_softc *mtsc = (struct mtethphy_softc *)sc;
	uint16_t reg, val0, val1, val2;
	int rv;

	rv = mmd_read(sc, daddr, regnum, &reg);
	if (rv != 0)
		return rv;
	val0 = reg;

	reg &= ~clr;
	reg |= set;
	val1 = reg;

	rv = mmd_write(sc, daddr, regnum, val1);
	if (rv != 0) {
		DPRINT_D(mtsc, INIT, "%s %04hx -> (WR failed(rv=%d))\n",
		    regname, val0, rv);
		return rv;
	}
	if ((mtsc->sc_debug_flags & MTETHPHY_DEBUG_REREAD_AFTER_WRITE) == 0) {
		DPRINT_D(mtsc, INIT, "%s %04hx -> %04hx\n",
		    regname, val0, val1);
		return rv;
	}

	/* Try to reread when MTETHPHY_DEBUG_REREAD_AFTER_WRITE is set. */
	rv = mmd_read(sc, daddr, regnum, &val2);
	if (rv != 0) {
		DPRINT_D(mtsc, INIT, "%s %04hx -> %04hx (reread failed)\n",
		    regname, val0, val1);
		return rv;
	}

	if (val1 == val2)
		DPRINT_D(mtsc, INIT, "%s %04hx -> %04hx\n",
		    regname, val0, val1);
	else
		DPRINT_D(mtsc, INIT, "%s %04hx -> %04hx -> %04hx\n",
		    regname, val0, val1, val2);

	return 0;
}
#else /* !MTETHPHY_DEBUG */
#define	DPRINT(mtsc, flags, fmt, args...)	__nothing
#define	DPRINT_F(mtsc, flags, fmt, args...)	__nothing
#define	DPRINT_D(mtsc, flags, fmt, args...)	__nothing
#define	DPRINT_DF(mtsc, flags, fmt, args...)	__nothing
#define MTEP_MMD_MODIFY(sc, d, r, c, s)		mmd_modify(sc, d, r, c, s)
#define MTEP_MMD_MODIFY2(sc, d, r, c, s, n)	mmd_modify(sc, d, r, c, s)
#define MTEP_MMD_SETBITS(sc, d, r, s)		mmd_modify(sc, d, r, 0, s)
#define MTEP_MMD_SETBITS2(sc, d, r, s)		mmd_modify(sc, d, r, 0, s)
#define MTEP_MMD_CLRBITS(sc, d, r, c)		mmd_modify(sc, d, r, c, 0)
#define MTEP_MMD_CLRBITS2(sc, d, r, c)		mmd_modify(sc, d, r, c, 0)
#endif /* MTETHPHY_DEBUG */

#endif /* _DEV_MII_MTETHPHY_DEBUG_H_ */
