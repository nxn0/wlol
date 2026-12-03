/*

  Broadcom B43 wireless driver
  IEEE 802.11n LCN-PHY support

  Copyright (c) 2011 Rafał Miłecki <zajec5@gmail.com>

  This program is free software; you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation; either version 2 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program; see the file COPYING.  If not, write to
  the Free Software Foundation, Inc., 51 Franklin Steet, Fifth Floor,
  Boston, MA 02110-1301, USA.

  This file incorporates work covered by the following copyright and
  permission notice:

      Copyright (c) 2010 Broadcom Corporation

      Permission to use, copy, modify, and/or distribute this software for any
      purpose with or without fee is hereby granted, provided that the above
      copyright notice and this permission notice appear in all copies.
*/

#include <linux/slab.h>
#include <linux/cordic.h>
#include <linux/math.h>
#include <linux/moduleparam.h>

#include "b43.h"
#include "phy_lcn.h"
#include "tables_phy_lcn.h"
#include "main.h"

struct lcn_tx_gains {
	u16 gm_gain;
	u16 pga_gain;
	u16 pad_gain;
	u16 dac_gain;
};

struct lcn_tx_iir_filter {
	u8 type;
	u16 values[16];
};

enum lcn_sense_type {
	B43_SENSE_TEMP,
	B43_SENSE_VBAT,
};

/**************************************************
 * Radio 2064.
 **************************************************/

/* wlc_lcnphy_radio_2064_channel_tune_4313 */
static void b43_radio_2064_channel_setup(struct b43_wldev *dev)
{
	u16 save[2];

	b43_radio_set(dev, 0x09d, 0x4);
	b43_radio_write(dev, 0x09e, 0xf);

	/* Channel specific values in theory, in practice always the same */
	b43_radio_write(dev, 0x02a, 0xb);
	b43_radio_maskset(dev, 0x030, ~0x3, 0xa);
	b43_radio_maskset(dev, 0x091, ~0x3, 0);
	b43_radio_maskset(dev, 0x038, ~0xf, 0x7);
	b43_radio_maskset(dev, 0x030, ~0xc, 0x8);
	b43_radio_maskset(dev, 0x05e, ~0xf, 0x8);
	b43_radio_maskset(dev, 0x05e, ~0xf0, 0x80);
	b43_radio_write(dev, 0x06c, 0x80);

	save[0] = b43_radio_read(dev, 0x044);
	save[1] = b43_radio_read(dev, 0x12b);

	b43_radio_set(dev, 0x044, 0x7);
	b43_radio_set(dev, 0x12b, 0xe);

	/* TODO */

	b43_radio_write(dev, 0x040, 0xfb);

	b43_radio_write(dev, 0x041, 0x9a);
	b43_radio_write(dev, 0x042, 0xa3);
	b43_radio_write(dev, 0x043, 0x0c);

	/* TODO */

	b43_radio_set(dev, 0x044, 0x0c);
	udelay(1);

	b43_radio_write(dev, 0x044, save[0]);
	b43_radio_write(dev, 0x12b, save[1]);

	if (dev->phy.rev == 1) {
		/* brcmsmac uses outdated 0x3 for 0x038 */
		b43_radio_write(dev, 0x038, 0x0);
		b43_radio_write(dev, 0x091, 0x7);
	}
}

/* wlc_radio_2064_init */
static void b43_radio_2064_init(struct b43_wldev *dev)
{
	if (b43_current_band(dev->wl) == NL80211_BAND_2GHZ) {
		b43_radio_write(dev, 0x09c, 0x0020);
		b43_radio_write(dev, 0x105, 0x0008);
	} else {
		/* TODO */
	}
	b43_radio_write(dev, 0x032, 0x0062);
	b43_radio_write(dev, 0x033, 0x0019);
	b43_radio_write(dev, 0x090, 0x0010);
	b43_radio_write(dev, 0x010, 0x0000);
	if (dev->phy.rev == 1) {
		b43_radio_write(dev, 0x060, 0x007f);
		b43_radio_write(dev, 0x061, 0x0072);
		b43_radio_write(dev, 0x062, 0x007f);
	}
	b43_radio_write(dev, 0x01d, 0x0002);
	b43_radio_write(dev, 0x01e, 0x0006);

	b43_phy_write(dev, 0x4ea, 0x4688);
	b43_phy_maskset(dev, 0x4eb, ~0x7, 0x2);
	b43_phy_mask(dev, 0x4eb, ~0x01c0);
	b43_phy_maskset(dev, 0x46a, 0xff00, 0x19);

	b43_lcntab_write(dev, B43_LCNTAB16(0x00, 0x55), 0);

	b43_radio_mask(dev, 0x05b, (u16) ~0xff02);
	b43_radio_set(dev, 0x004, 0x40);
	b43_radio_set(dev, 0x120, 0x10);
	b43_radio_set(dev, 0x078, 0x80);
	b43_radio_set(dev, 0x129, 0x2);
	b43_radio_set(dev, 0x057, 0x1);
	b43_radio_set(dev, 0x05b, 0x2);

	/* TODO: wait for some bit to be set */
	b43_radio_read(dev, 0x05c);

	b43_radio_mask(dev, 0x05b, (u16) ~0xff02);
	b43_radio_mask(dev, 0x057, (u16) ~0xff01);

	b43_phy_write(dev, 0x933, 0x2d6b);
	b43_phy_write(dev, 0x934, 0x2d6b);
	b43_phy_write(dev, 0x935, 0x2d6b);
	b43_phy_write(dev, 0x936, 0x2d6b);
	b43_phy_write(dev, 0x937, 0x016b);

	b43_radio_mask(dev, 0x057, (u16) ~0xff02);
	b43_radio_write(dev, 0x0c2, 0x006f);
}

/**************************************************
 * Various PHY ops
 **************************************************/

/* wlc_lcnphy_toggle_afe_pwdn */
static void b43_phy_lcn_afe_set_unset(struct b43_wldev *dev)
{
	u16 afe_ctl2 = b43_phy_read(dev, B43_PHY_LCN_AFE_CTL2);
	u16 afe_ctl1 = b43_phy_read(dev, B43_PHY_LCN_AFE_CTL1);

	b43_phy_write(dev, B43_PHY_LCN_AFE_CTL2, afe_ctl2 | 0x1);
	b43_phy_write(dev, B43_PHY_LCN_AFE_CTL1, afe_ctl1 | 0x1);

	b43_phy_write(dev, B43_PHY_LCN_AFE_CTL2, afe_ctl2 & ~0x1);
	b43_phy_write(dev, B43_PHY_LCN_AFE_CTL1, afe_ctl1 & ~0x1);

	b43_phy_write(dev, B43_PHY_LCN_AFE_CTL2, afe_ctl2);
	b43_phy_write(dev, B43_PHY_LCN_AFE_CTL1, afe_ctl1);
}

/* wlc_lcnphy_get_pa_gain */
static u16 b43_phy_lcn_get_pa_gain(struct b43_wldev *dev)
{
	return (b43_phy_read(dev, 0x4fb) & 0x7f00) >> 8;
}

/* wlc_lcnphy_set_dac_gain */
static void b43_phy_lcn_set_dac_gain(struct b43_wldev *dev, u16 dac_gain)
{
	u16 dac_ctrl;

	dac_ctrl = b43_phy_read(dev, 0x439);
	dac_ctrl = dac_ctrl & 0xc7f;
	dac_ctrl = dac_ctrl | (dac_gain << 7);
	b43_phy_maskset(dev, 0x439, ~0xfff, dac_ctrl);
}

/* wlc_lcnphy_set_bbmult */
static void b43_phy_lcn_set_bbmult(struct b43_wldev *dev, u8 m0)
{
	b43_lcntab_write(dev, B43_LCNTAB16(0x00, 0x57), m0 << 8);
}

/* wlc_lcnphy_clear_tx_power_offsets */
static void b43_phy_lcn_clear_tx_power_offsets(struct b43_wldev *dev)
{
	u8 i;

	if (1) { /* FIXME */
		b43_phy_write(dev, B43_PHY_LCN_TABLE_ADDR, (0x7 << 10) | 0x340);
		for (i = 0; i < 30; i++) {
			b43_phy_write(dev, B43_PHY_LCN_TABLE_DATAHI, 0);
			b43_phy_write(dev, B43_PHY_LCN_TABLE_DATALO, 0);
		}
	}

	b43_phy_write(dev, B43_PHY_LCN_TABLE_ADDR, (0x7 << 10) | 0x80);
	for (i = 0; i < 64; i++) {
		b43_phy_write(dev, B43_PHY_LCN_TABLE_DATAHI, 0);
		b43_phy_write(dev, B43_PHY_LCN_TABLE_DATALO, 0);
	}
}

/* wlc_lcnphy_rev0_baseband_init */
static void b43_phy_lcn_rev0_baseband_init(struct b43_wldev *dev)
{
	b43_radio_write(dev, 0x11c, 0);

	b43_phy_write(dev, 0x43b, 0);
	b43_phy_write(dev, 0x43c, 0);
	b43_phy_write(dev, 0x44c, 0);
	b43_phy_write(dev, 0x4e6, 0);
	b43_phy_write(dev, 0x4f9, 0);
	b43_phy_write(dev, 0x4b0, 0);
	b43_phy_write(dev, 0x938, 0);
	b43_phy_write(dev, 0x4b0, 0);
	b43_phy_write(dev, 0x44e, 0);

	b43_phy_set(dev, 0x567, 0x03);

	b43_phy_set(dev, 0x44a, 0x44);
	b43_phy_write(dev, 0x44a, 0x80);

	if (!(dev->dev->bus_sprom->boardflags_lo & B43_BFL_FEM))
		; /* TODO */
	b43_phy_maskset(dev, 0x634, ~0xff, 0xc);
	if (dev->dev->bus_sprom->boardflags_lo & B43_BFL_FEM) {
		b43_phy_maskset(dev, 0x634, ~0xff, 0xa);
		b43_phy_write(dev, 0x910, 0x1);
	}

	b43_phy_write(dev, 0x910, 0x1);

	b43_phy_maskset(dev, 0x448, ~0x300, 0x100);
	b43_phy_maskset(dev, 0x608, ~0xff, 0x17);
	b43_phy_maskset(dev, 0x604, ~0x7ff, 0x3ea);
}

/* wlc_lcnphy_bu_tweaks */
static void b43_phy_lcn_bu_tweaks(struct b43_wldev *dev)
{
	b43_phy_set(dev, 0x805, 0x1);

	b43_phy_maskset(dev, 0x42f, ~0x7, 0x3);
	b43_phy_maskset(dev, 0x030, ~0x7, 0x3);

	b43_phy_write(dev, 0x414, 0x1e10);
	b43_phy_write(dev, 0x415, 0x0640);

	b43_phy_maskset(dev, 0x4df, (u16) ~0xff00, 0xf700);

	b43_phy_set(dev, 0x44a, 0x44);
	b43_phy_write(dev, 0x44a, 0x80);

	b43_phy_maskset(dev, 0x434, ~0xff, 0xfd);
	b43_phy_maskset(dev, 0x420, ~0xff, 0x10);

	if (dev->dev->bus_sprom->board_rev >= 0x1204)
		b43_radio_set(dev, 0x09b, 0xf0);

	b43_phy_write(dev, 0x7d6, 0x0902);

	b43_phy_maskset(dev, 0x429, ~0xf, 0x9);
	b43_phy_maskset(dev, 0x429, ~(0x3f << 4), 0xe << 4);

	if (dev->phy.rev == 1) {
		b43_phy_maskset(dev, 0x423, ~0xff, 0x46);
		b43_phy_maskset(dev, 0x411, ~0xff, 1);
		b43_phy_set(dev, 0x434, 0xff); /* FIXME: update to wl */

		/* TODO: wl operates on PHY 0x416, brcmsmac is outdated here */

		b43_phy_maskset(dev, 0x656, ~0xf, 2);
		b43_phy_set(dev, 0x44d, 4);

		b43_radio_set(dev, 0x0f7, 0x4);
		b43_radio_mask(dev, 0x0f1, ~0x3);
		b43_radio_maskset(dev, 0x0f2, ~0xf8, 0x90);
		b43_radio_maskset(dev, 0x0f3, ~0x3, 0x2);
		b43_radio_maskset(dev, 0x0f3, ~0xf0, 0xa0);

		b43_radio_set(dev, 0x11f, 0x2);

		b43_phy_lcn_clear_tx_power_offsets(dev);

		/* TODO: something more? */
	}
}

/* wlc_lcnphy_vbat_temp_sense_setup */
static void b43_phy_lcn_sense_setup(struct b43_wldev *dev,
				    enum lcn_sense_type sense_type)
{
	u8 auxpga_vmidcourse, auxpga_vmidfine, auxpga_gain;
	u16 auxpga_vmid;
	u8 tx_pwr_idx;
	u8 i;

	u16 save_radio_regs[6][2] = {
		{ 0x007, 0 }, { 0x0ff, 0 }, { 0x11f, 0 }, { 0x005, 0 },
		{ 0x025, 0 }, { 0x112, 0 },
	};
	u16 save_phy_regs[14][2] = {
		{ 0x503, 0 }, { 0x4a4, 0 }, { 0x4d0, 0 }, { 0x4d9, 0 },
		{ 0x4da, 0 }, { 0x4a6, 0 }, { 0x938, 0 }, { 0x939, 0 },
		{ 0x4d8, 0 }, { 0x4d0, 0 }, { 0x4d7, 0 }, { 0x4a5, 0 },
		{ 0x40d, 0 }, { 0x4a2, 0 },
	};
	u16 save_radio_4a4;

	msleep(1);

	/* Save */
	for (i = 0; i < 6; i++)
		save_radio_regs[i][1] = b43_radio_read(dev,
						       save_radio_regs[i][0]);
	for (i = 0; i < 14; i++)
		save_phy_regs[i][1] = b43_phy_read(dev, save_phy_regs[i][0]);
	b43_mac_suspend(dev);
	save_radio_4a4 = b43_radio_read(dev, 0x4a4);
	/* wlc_lcnphy_set_tx_pwr_ctrl(pi, LCNPHY_TX_PWR_CTRL_OFF); */
	tx_pwr_idx = dev->phy.lcn->tx_pwr_curr_idx;

	/* Setup */
	/* TODO: wlc_lcnphy_set_tx_pwr_by_index(pi, 127); */
	b43_radio_set(dev, 0x007, 0x1);
	b43_radio_set(dev, 0x0ff, 0x10);
	b43_radio_set(dev, 0x11f, 0x4);

	b43_phy_mask(dev, 0x503, ~0x1);
	b43_phy_mask(dev, 0x503, ~0x4);
	b43_phy_mask(dev, 0x4a4, ~0x4000);
	b43_phy_mask(dev, 0x4a4, (u16) ~0x8000);
	b43_phy_mask(dev, 0x4d0, ~0x20);
	b43_phy_set(dev, 0x4a5, 0xff);
	b43_phy_maskset(dev, 0x4a5, ~0x7000, 0x5000);
	b43_phy_mask(dev, 0x4a5, ~0x700);
	b43_phy_maskset(dev, 0x40d, ~0xff, 64);
	b43_phy_maskset(dev, 0x40d, ~0x700, 0x600);
	b43_phy_maskset(dev, 0x4a2, ~0xff, 64);
	b43_phy_maskset(dev, 0x4a2, ~0x700, 0x600);
	b43_phy_maskset(dev, 0x4d9, ~0x70, 0x20);
	b43_phy_maskset(dev, 0x4d9, ~0x700, 0x300);
	b43_phy_maskset(dev, 0x4d9, ~0x7000, 0x1000);
	b43_phy_mask(dev, 0x4da, ~0x1000);
	b43_phy_set(dev, 0x4da, 0x2000);
	b43_phy_set(dev, 0x4a6, 0x8000);

	b43_radio_write(dev, 0x025, 0xc);
	b43_radio_set(dev, 0x005, 0x8);
	b43_phy_set(dev, 0x938, 0x4);
	b43_phy_set(dev, 0x939, 0x4);
	b43_phy_set(dev, 0x4a4, 0x1000);

	/* FIXME: don't hardcode */
	b43_lcntab_write(dev, B43_LCNTAB16(0x8, 0x6), 0x640);

	switch (sense_type) {
	case B43_SENSE_TEMP:
		b43_phy_set(dev, 0x4d7, 0x8);
		b43_phy_maskset(dev, 0x4d7, ~0x7000, 0x1000);
		auxpga_vmidcourse = 8;
		auxpga_vmidfine = 0x4;
		auxpga_gain = 2;
		b43_radio_set(dev, 0x082, 0x20);
		break;
	case B43_SENSE_VBAT:
		b43_phy_set(dev, 0x4d7, 0x8);
		b43_phy_maskset(dev, 0x4d7, ~0x7000, 0x3000);
		auxpga_vmidcourse = 7;
		auxpga_vmidfine = 0xa;
		auxpga_gain = 2;
		break;
	}
	auxpga_vmid = (0x200 | (auxpga_vmidcourse << 4) | auxpga_vmidfine);

	b43_phy_set(dev, 0x4d8, 0x1);
	b43_phy_maskset(dev, 0x4d8, ~(0x3ff << 2), auxpga_vmid << 2);
	b43_phy_set(dev, 0x4d8, 0x2);
	b43_phy_maskset(dev, 0x4d8, ~(0x7 << 12), auxpga_gain << 12);
	b43_phy_set(dev, 0x4d0, 0x20);
	b43_radio_write(dev, 0x112, 0x6);

	b43_dummy_transmission(dev, true, false);
	/* Wait if not done */
	if (!(b43_phy_read(dev, 0x476) & 0x8000))
		udelay(10);

	/* Restore */
	for (i = 0; i < 6; i++)
		b43_radio_write(dev, save_radio_regs[i][0],
				save_radio_regs[i][1]);
	for (i = 0; i < 14; i++)
		b43_phy_write(dev, save_phy_regs[i][0], save_phy_regs[i][1]);
	/* TODO: wlc_lcnphy_set_tx_pwr_by_index(tx_pwr_idx) */
	b43_radio_write(dev, 0x4a4, save_radio_4a4);

	b43_mac_enable(dev);

	msleep(1);
}

static bool b43_phy_lcn_load_tx_iir_cck_filter(struct b43_wldev *dev,
					       u8 filter_type)
{
	int i, j;
	u16 phy_regs[] = { 0x910, 0x91e, 0x91f, 0x924, 0x925, 0x926, 0x920,
			   0x921, 0x927, 0x928, 0x929, 0x922, 0x923, 0x930,
			   0x931, 0x932 };
	/* Table is from brcmsmac, values for type 25 were outdated, probably
	 * others need updating too */
	struct lcn_tx_iir_filter tx_iir_filters_cck[] = {
		{ 0,  { 1, 415, 1874, 64, 128, 64, 792, 1656, 64, 128, 64, 778,
			1582, 64, 128, 64 } },
		{ 1,  { 1, 402, 1847, 259, 59, 259, 671, 1794, 68, 54, 68, 608,
			1863, 93, 167, 93 } },
		{ 2,  { 1, 415, 1874, 64, 128, 64, 792, 1656, 192, 384, 192,
			778, 1582, 64, 128, 64 } },
		{ 3,  { 1, 302, 1841, 129, 258, 129, 658, 1720, 205, 410, 205,
			754, 1760, 170, 340, 170 } },
		{ 20, { 1, 360, 1884, 242, 1734, 242, 752, 1720, 205, 1845, 205,
			767, 1760, 256, 185, 256 } },
		{ 21, { 1, 360, 1884, 149, 1874, 149, 752, 1720, 205, 1883, 205,
			767, 1760, 256, 273, 256 } },
		{ 22, { 1, 360, 1884, 98, 1948, 98, 752, 1720, 205, 1924, 205,
			767, 1760, 256, 352, 256 } },
		{ 23, { 1, 350, 1884, 116, 1966, 116, 752, 1720, 205, 2008, 205,
			767, 1760, 128, 233, 128 } },
		{ 24, { 1, 325, 1884, 32, 40, 32, 756, 1720, 256, 471, 256, 766,
			1760, 256, 1881, 256 } },
		{ 25, { 1, 299, 1884, 51, 64, 51, 736, 1720, 256, 471, 256, 765,
			1760, 262, 1878, 262 } },
		/* brcmsmac version { 25, { 1, 299, 1884, 51, 64, 51, 736, 1720,
		 * 256, 471, 256, 765, 1760, 256, 1881, 256 } }, */
		{ 26, { 1, 277, 1943, 39, 117, 88, 637, 1838, 64, 192, 144, 614,
			1864, 128, 384, 288 } },
		{ 27, { 1, 245, 1943, 49, 147, 110, 626, 1838, 256, 768, 576,
			613, 1864, 128, 384, 288 } },
		{ 30, { 1, 302, 1841, 61, 122, 61, 658, 1720, 205, 410, 205,
			754, 1760, 170, 340, 170 } },
	};

	for (i = 0; i < ARRAY_SIZE(tx_iir_filters_cck); i++) {
		if (tx_iir_filters_cck[i].type == filter_type) {
			for (j = 0; j < 16; j++)
				b43_phy_write(dev, phy_regs[j],
					      tx_iir_filters_cck[i].values[j]);
			return true;
		}
	}

	return false;
}

static bool b43_phy_lcn_load_tx_iir_ofdm_filter(struct b43_wldev *dev,
						u8 filter_type)
{
	int i, j;
	u16 phy_regs[] = { 0x90f, 0x900, 0x901, 0x906, 0x907, 0x908, 0x902,
			   0x903, 0x909, 0x90a, 0x90b, 0x904, 0x905, 0x90c,
			   0x90d, 0x90e };
	struct lcn_tx_iir_filter tx_iir_filters_ofdm[] = {
		{ 0, { 0, 0xa2, 0x0, 0x100, 0x100, 0x0, 0x0, 0x0, 0x100, 0x0,
		       0x0, 0x278, 0xfea0, 0x80, 0x100, 0x80 } },
		{ 1, { 0, 374, 0xFF79, 16, 32, 16, 799, 0xFE74, 50, 32, 50, 750,
		       0xFE2B, 212, 0xFFCE, 212 } },
		{ 2, { 0, 375, 0xFF16, 37, 76, 37, 799, 0xFE74, 32, 20, 32, 748,
		       0xFEF2, 128, 0xFFE2, 128 } },
	};

	for (i = 0; i < ARRAY_SIZE(tx_iir_filters_ofdm); i++) {
		if (tx_iir_filters_ofdm[i].type == filter_type) {
			for (j = 0; j < 16; j++)
				b43_phy_write(dev, phy_regs[j],
					      tx_iir_filters_ofdm[i].values[j]);
			return true;
		}
	}

	return false;
}

/* wlc_lcnphy_set_tx_gain_override */
static void b43_phy_lcn_set_tx_gain_override(struct b43_wldev *dev, bool enable)
{
	b43_phy_maskset(dev, 0x4b0, ~(0x1 << 7), enable << 7);
	b43_phy_maskset(dev, 0x4b0, ~(0x1 << 14), enable << 14);
	b43_phy_maskset(dev, 0x43b, ~(0x1 << 6), enable << 6);
}

/* wlc_lcnphy_set_tx_gain */
static void b43_phy_lcn_set_tx_gain(struct b43_wldev *dev,
				    struct lcn_tx_gains *target_gains)
{
	u16 pa_gain = b43_phy_lcn_get_pa_gain(dev);

	b43_phy_write(dev, 0x4b5,
		      (target_gains->gm_gain | (target_gains->pga_gain << 8)));
	b43_phy_maskset(dev, 0x4fb, ~0x7fff,
			(target_gains->pad_gain | (pa_gain << 8)));
	b43_phy_write(dev, 0x4fc,
		      (target_gains->gm_gain | (target_gains->pga_gain << 8)));
	b43_phy_maskset(dev, 0x4fd, ~0x7fff,
			(target_gains->pad_gain | (pa_gain << 8)));

	b43_phy_lcn_set_dac_gain(dev, target_gains->dac_gain);
	b43_phy_lcn_set_tx_gain_override(dev, true);
}

/* wlc_lcnphy_tx_pwr_ctrl_init */
static void b43_phy_lcn_tx_pwr_ctl_init(struct b43_wldev *dev)
{
	struct lcn_tx_gains tx_gains;
	u8 bbmult;

	b43_mac_suspend(dev);

	if (!dev->phy.lcn->hw_pwr_ctl_capable) {
		if (b43_current_band(dev->wl) == NL80211_BAND_2GHZ) {
			tx_gains.gm_gain = 4;
			tx_gains.pga_gain = 12;
			tx_gains.pad_gain = 12;
			tx_gains.dac_gain = 0;
			bbmult = 150;
		} else {
			tx_gains.gm_gain = 7;
			tx_gains.pga_gain = 15;
			tx_gains.pad_gain = 14;
			tx_gains.dac_gain = 0;
			bbmult = 150;
		}
		b43_phy_lcn_set_tx_gain(dev, &tx_gains);
		b43_phy_lcn_set_bbmult(dev, bbmult);
		b43_phy_lcn_sense_setup(dev, B43_SENSE_TEMP);
	} else {
		b43err(dev->wl, "TX power control not supported for this HW\n");
	}

	b43_mac_enable(dev);
}

/* wlc_lcnphy_txrx_spur_avoidance_mode */
static void b43_phy_lcn_txrx_spur_avoidance_mode(struct b43_wldev *dev,
						 bool enable)
{
	if (enable) {
		b43_phy_write(dev, 0x942, 0x7);
		b43_phy_write(dev, 0x93b, ((1 << 13) + 23));
		b43_phy_write(dev, 0x93c, ((1 << 13) + 1989));

		b43_phy_write(dev, 0x44a, 0x084);
		b43_phy_write(dev, 0x44a, 0x080);
		b43_phy_write(dev, 0x6d3, 0x2222);
		b43_phy_write(dev, 0x6d3, 0x2220);
	} else {
		b43_phy_write(dev, 0x942, 0x0);
		b43_phy_write(dev, 0x93b, ((0 << 13) + 23));
		b43_phy_write(dev, 0x93c, ((0 << 13) + 1989));
	}
	b43_mac_switch_freq(dev, enable);
}

/**************************************************
 * Calibration.
 *
 * TX IQ/LO and RX IQ calibration, ported from brcmsmac
 * (brcm80211/brcmsmac/phy/phy_lcn.c, ISC, Copyright (c) 2010 Broadcom
 * Corporation). The BCM4313 (LCN rev 1, 2.4 GHz) sequence and constants were
 * checked against the Broadcom wl driver. Where the two differ, this follows
 * wl and says so in a comment.
 **************************************************/

static bool b43_lcn_cal = true;
module_param_named(lcncal, b43_lcn_cal, bool, 0444);
MODULE_PARM_DESC(lcncal, "Run TX IQ/LO and RX IQ calibration on LCN-PHY at init (default: on)");

#define B43_LCN_TBL_IQLOCAL		0x00
#define B43_LCN_TBL_TXPWRCTL		0x07
#define B43_LCN_TBL_SAMPLEPLAY		0x15

#define B43_LCN_TXPWRCTL_GAIN_OFFSET	192
#define B43_LCN_TXPWRCTL_IQ_OFFSET	320
#define B43_LCN_TXPWRCTL_LO_OFFSET	448
#define B43_LCN_TXPWRCTL_PWR_OFFSET	576

#define B43_LCN_TX_PWR_CTRL_OFF		0
#define B43_LCN_TX_PWR_CTRL_MASK	0xE000

/* TX IQ/LO calibration commands (same for full cal and recal) */
static const u16 b43_lcn_iqlo_cal_cmds[] = {
	0x8434, 0x8334, 0x8084, 0x8267, 0x8056, 0x8234,
};
static const u16 b43_lcn_iqlo_cal_cmd_nums[] = {
	0x7a97, 0x7a97, 0x7a97, 0x7a87, 0x7a87, 0x7b97,
};

/* Identical to the BCM4313 tables in wl */
static const u16 b43_lcn_iqcal_loft_gainladder[20] = {
	0x0200, 0x0300, 0x0400, 0x0600, 0x0800, 0x0b00, 0x1000, 0x1001,
	0x1002, 0x1003, 0x1004, 0x1005, 0x1006, 0x1007, 0x1707, 0x2007,
	0x2d07, 0x4007, 0x5b07, 0x8007,
};
static const u16 b43_lcn_iqcal_ir_gainladder[20] = {
	0x0100, 0x0200, 0x0400, 0x0600, 0x0800, 0x0b00, 0x1000, 0x1700,
	0x2000, 0x2d00, 0x4000, 0x4001, 0x4002, 0x4003, 0x4004, 0x4005,
	0x4006, 0x4007, 0x5b07, 0x8007,
};

/*
 * Radio registers saved around the IQ/LO loopback. brcmsmac saves 20, wl saves
 * these 24 (the extra ones are only written on other radios, so saving them
 * here is harmless).
 */
static const u16 b43_lcn_iqlo_loopback_rf_regs[24] = {
	0x036, 0x11a, 0x03a, 0x025, 0x028, 0x005, 0x112, 0x0ff,
	0x11f, 0x00b, 0x113, 0x007, 0x0fc, 0x0fd, 0x0ff, 0x0c0,
	0x0ca, 0x0c5, 0x012, 0x057, 0x059, 0x05c, 0x078, 0x092,
};

static const u16 b43_lcn_rxiq_cal_rf_regs[11] = {
	0x098, 0x116, 0x12c, 0x06a, 0x00b, 0x01b, 0x113, 0x01d, 0x114, 0x02e,
	0x12a,
};

/* brcmsmac-style read-modify-write: (old & ~mask) | (val & mask) */
static void b43_lcn_phy_mod(struct b43_wldev *dev, u16 reg, u16 mask, u16 val)
{
	b43_phy_maskset(dev, reg, ~mask, val & mask);
}

static void b43_lcn_radio_mod(struct b43_wldev *dev, u16 reg, u16 mask,
			      u16 val)
{
	b43_radio_maskset(dev, reg, ~mask, val & mask);
}

static void b43_lcn_tbl_read16(struct b43_wldev *dev, u8 id, u16 offset,
			       u16 *data, unsigned int len)
{
	b43_lcntab_read_bulk(dev, B43_LCNTAB16(id, offset), len, data);
}

static void b43_lcn_tbl_write16(struct b43_wldev *dev, u8 id, u16 offset,
				const u16 *data, unsigned int len)
{
	b43_lcntab_write_bulk(dev, B43_LCNTAB16(id, offset), len, data);
}

static void b43_phy_lcn_get_tx_gain(struct b43_wldev *dev,
				    struct lcn_tx_gains *gains)
{
	u16 rfgain0 = b43_phy_read(dev, 0x4b5);
	u16 rfgain1 = b43_phy_read(dev, 0x4fb) & 0x7fff;

	gains->dac_gain = (b43_phy_read(dev, 0x439) & 0x380) >> 7;
	gains->gm_gain = rfgain0 & 0xff;
	gains->pga_gain = (rfgain0 >> 8) & 0xff;
	gains->pad_gain = rfgain1 & 0xff;
}

static bool b43_phy_lcn_tx_gain_override_enabled(struct b43_wldev *dev)
{
	return b43_phy_read(dev, 0x43b) & (0x1 << 6);
}

static u8 b43_phy_lcn_get_bbmult(struct b43_wldev *dev)
{
	return b43_lcntab_read(dev, B43_LCNTAB16(B43_LCN_TBL_IQLOCAL, 87)) >> 8;
}

static void b43_phy_lcn_set_pa_gain(struct b43_wldev *dev, u16 gain)
{
	b43_lcn_phy_mod(dev, 0x4fb, 0x7f00, gain << 8);
	b43_lcn_phy_mod(dev, 0x4fd, 0x7f00, gain << 8);
}

static void b43_phy_lcn_get_tx_iqcc(struct b43_wldev *dev, u16 *a, u16 *b)
{
	u16 iqcc[2];

	b43_lcn_tbl_read16(dev, B43_LCN_TBL_IQLOCAL, 80, iqcc, 2);
	*a = iqcc[0];
	*b = iqcc[1];
}

static void b43_phy_lcn_set_tx_iqcc(struct b43_wldev *dev, u16 a, u16 b)
{
	u16 iqcc[2] = { a, b };

	b43_lcn_tbl_write16(dev, B43_LCN_TBL_IQLOCAL, 80, iqcc, 2);
}

static u16 b43_phy_lcn_get_tx_locc(struct b43_wldev *dev)
{
	return b43_lcntab_read(dev, B43_LCNTAB16(B43_LCN_TBL_IQLOCAL, 85));
}

static void b43_phy_lcn_set_tx_locc(struct b43_wldev *dev, u16 didq)
{
	b43_lcntab_write(dev, B43_LCNTAB16(B43_LCN_TBL_IQLOCAL, 85), didq);
}

#define B43_LCN_IQLOCC_READ(val) \
	((u8)(-(s8)(((val) & 0xf0) >> 4) + (s8)((val) & 0x0f)))

static void b43_phy_lcn_get_radio_loft(struct b43_wldev *dev,
				       u8 *ei0, u8 *eq0, u8 *fi0, u8 *fq0)
{
	*ei0 = B43_LCN_IQLOCC_READ(b43_radio_read(dev, 0x089));
	*eq0 = B43_LCN_IQLOCC_READ(b43_radio_read(dev, 0x08a));
	*fi0 = B43_LCN_IQLOCC_READ(b43_radio_read(dev, 0x08b));
	*fq0 = B43_LCN_IQLOCC_READ(b43_radio_read(dev, 0x08c));
}

static u16 b43_phy_lcn_get_tx_pwr_ctrl(struct b43_wldev *dev)
{
	return b43_phy_read(dev, 0x4a4) & B43_LCN_TX_PWR_CTRL_MASK;
}

/*
 * wlc_lcnphy_set_tx_pwr_ctrl, OFF mode only. b43 does not support hardware
 * or temperature-based TX power control on LCN yet, so the only state it is
 * ever in (and the only one the calibration code asks for) is OFF.
 */
static void b43_phy_lcn_set_tx_pwr_ctrl(struct b43_wldev *dev, u16 mode)
{
	if (WARN_ON_ONCE(mode != B43_LCN_TX_PWR_CTRL_OFF))
		mode = B43_LCN_TX_PWR_CTRL_OFF;

	b43_lcn_phy_mod(dev, 0x6da, 0x1 << 6, 0);
	b43_lcn_phy_mod(dev, 0x6a3, 0x1 << 4, 0x1 << 4);

	if (b43_phy_lcn_get_tx_pwr_ctrl(dev) != mode) {
		b43_phy_lcn_set_tx_gain_override(dev, true);
		b43_lcn_phy_mod(dev, 0x4a4, B43_LCN_TX_PWR_CTRL_MASK, mode);
	}
}

/* wlc_lcnphy_set_tx_pwr_by_index (tempsense-based power control not enabled) */
static void b43_phy_lcn_set_tx_pwr_by_index(struct b43_wldev *dev, int index)
{
	struct lcn_tx_gains gains;
	u32 bbmultiqcomp, txgain, locoeffs, rfpower;

	dev->phy.lcn->current_index = index;

	b43_phy_lcn_set_tx_pwr_ctrl(dev, B43_LCN_TX_PWR_CTRL_OFF);

	bbmultiqcomp = b43_lcntab_read(dev, B43_LCNTAB32(B43_LCN_TBL_TXPWRCTL,
					B43_LCN_TXPWRCTL_IQ_OFFSET + index));
	txgain = b43_lcntab_read(dev, B43_LCNTAB32(B43_LCN_TBL_TXPWRCTL,
				 B43_LCN_TXPWRCTL_GAIN_OFFSET + index));

	gains.gm_gain = txgain & 0xff;
	gains.pga_gain = (txgain >> 8) & 0xff;
	gains.pad_gain = (txgain >> 16) & 0xff;
	gains.dac_gain = (bbmultiqcomp >> 28) & 0x07;
	b43_phy_lcn_set_tx_gain(dev, &gains);
	b43_phy_lcn_set_pa_gain(dev, (txgain >> 24) & 0x7f);

	b43_phy_lcn_set_bbmult(dev, (bbmultiqcomp >> 20) & 0xff);
	b43_phy_lcn_set_tx_gain_override(dev, true);

	b43_phy_lcn_set_tx_iqcc(dev, (bbmultiqcomp >> 10) & 0x3ff,
				bbmultiqcomp & 0x3ff);

	locoeffs = b43_lcntab_read(dev, B43_LCNTAB32(B43_LCN_TBL_TXPWRCTL,
				   B43_LCN_TXPWRCTL_LO_OFFSET + index));
	b43_phy_lcn_set_tx_locc(dev, locoeffs);

	rfpower = b43_lcntab_read(dev, B43_LCNTAB32(B43_LCN_TBL_TXPWRCTL,
				  B43_LCN_TXPWRCTL_PWR_OFFSET + index));
	b43_lcn_phy_mod(dev, 0x6a6, 0x1fff, rfpower * 8);
}

static void b43_phy_lcn_set_trsw_override(struct b43_wldev *dev, bool tx,
					  bool rx)
{
	b43_lcn_phy_mod(dev, 0x44d, (0x1 << 1) | (0x1 << 0),
			(tx ? (0x1 << 1) : 0) | (rx ? (0x1 << 0) : 0));
	b43_phy_set(dev, 0x44c, (0x1 << 1) | (0x1 << 0));
}

static void b43_phy_lcn_clear_trsw_override(struct b43_wldev *dev)
{
	b43_phy_mask(dev, 0x44c, (u16)~((0x1 << 1) | (0x1 << 0)));
}

/* wlc_lcnphy_tx_pu, 2.4 GHz only */
static void b43_phy_lcn_tx_pu(struct b43_wldev *dev, bool enable)
{
	if (!enable) {
		b43_phy_mask(dev, 0x43b, (u16)~((0x1 << 1) | (0x1 << 4)));
		b43_lcn_phy_mod(dev, 0x43c, 0x1 << 1, 0x1 << 1);
		b43_phy_mask(dev, 0x44c, (u16)~((0x1 << 3) | (0x1 << 5) |
						(0x1 << 12) | (0x1 << 0) |
						(0x1 << 1) | (0x1 << 2)));
		b43_phy_mask(dev, 0x44d,
			     (u16)~((0x1 << 3) | (0x1 << 5) | (0x1 << 14)));
		b43_lcn_phy_mod(dev, 0x44d, 0x1 << 2, 0x1 << 2);
		b43_lcn_phy_mod(dev, 0x44d, (0x1 << 1) | (0x1 << 0), 0x1 << 0);
		b43_phy_mask(dev, 0x4f9,
			     (u16)~((0x1 << 0) | (0x1 << 1) | (0x1 << 2)));
		b43_phy_mask(dev, 0x4fa,
			     (u16)~((0x1 << 0) | (0x1 << 1) | (0x1 << 2)));
		return;
	}

	b43_lcn_phy_mod(dev, 0x43b, 0x1 << 1, 0x1 << 1);
	b43_lcn_phy_mod(dev, 0x43c, 0x1 << 1, 0);
	b43_lcn_phy_mod(dev, 0x43b, 0x1 << 4, 0x1 << 4);
	b43_lcn_phy_mod(dev, 0x43c, 0x1 << 6, 0);
	b43_lcn_phy_mod(dev, 0x44c, 0x1 << 12, 0x1 << 12);
	b43_lcn_phy_mod(dev, 0x44d, 0x1 << 14, 0x1 << 14);

	b43_phy_lcn_set_trsw_override(dev, true, false);

	b43_lcn_phy_mod(dev, 0x44d, 0x1 << 2, 0);
	b43_lcn_phy_mod(dev, 0x44c, 0x1 << 2, 0x1 << 2);

	b43_lcn_phy_mod(dev, 0x44c, 0x1 << 3, 0x1 << 3);
	b43_lcn_phy_mod(dev, 0x44d, 0x1 << 3, 0x1 << 3);
	b43_lcn_phy_mod(dev, 0x44c, 0x1 << 5, 0x1 << 5);
	b43_lcn_phy_mod(dev, 0x44d, 0x1 << 5, 0);
	b43_lcn_phy_mod(dev, 0x4f9, 0x1 << 1, 0x1 << 1);
	b43_lcn_phy_mod(dev, 0x4fa, 0x1 << 1, 0x1 << 1);
	b43_lcn_phy_mod(dev, 0x4f9, 0x1 << 2, 0x1 << 2);
	b43_lcn_phy_mod(dev, 0x4fa, 0x1 << 2, 0x1 << 2);
	b43_lcn_phy_mod(dev, 0x4f9, 0x1 << 0, 0x1 << 0);
	b43_lcn_phy_mod(dev, 0x4fa, 0x1 << 0, 0x1 << 0);
}

/* wlc_lcnphy_deaf_mode, 20 MHz only */
static void b43_phy_lcn_deaf_mode(struct b43_wldev *dev, bool mode)
{
	b43_lcn_phy_mod(dev, 0x4b0, 0x1 << 5, mode << 5);
	b43_lcn_phy_mod(dev, 0x4b1, 0x1 << 9, 0);
	b43_lcn_phy_mod(dev, 0x410, (0x1 << 6) | (0x1 << 5),
			(!mode) << 6 | (!mode) << 5);
	b43_lcn_phy_mod(dev, 0x410, 0x1 << 7, mode << 7);
}

static void b43_phy_lcn_run_samples(struct b43_wldev *dev, u16 num_samps,
				    u16 num_loops, u16 wait, bool iqcalmode)
{
	b43_phy_set(dev, 0x6da, 0x8080);

	b43_lcn_phy_mod(dev, 0x642, 0x7f, num_samps - 1);
	if (num_loops != 0xffff)
		num_loops--;
	b43_lcn_phy_mod(dev, 0x640, 0xffff, num_loops);
	b43_lcn_phy_mod(dev, 0x641, 0xffff, wait);

	if (iqcalmode) {
		b43_phy_mask(dev, 0x453, (u16)~(0x1 << 15));
		b43_phy_set(dev, 0x453, 0x1 << 15);
	} else {
		b43_phy_write(dev, 0x63f, 1);
		b43_phy_lcn_tx_pu(dev, true);
	}

	b43_radio_set(dev, 0x112, 0x6);
}

static void b43_phy_lcn_start_tx_tone(struct b43_wldev *dev, s32 f_kHz,
				      u16 max_val, bool iqcalmode)
{
	struct b43_phy_lcn *lcn = dev->phy.lcn;
	const u32 phy_bw = 40;
	u32 data_buf[64];
	u16 num_samps, t, k;
	s32 theta = 0, rot;

	lcn->tx_tone_freq = f_kHz;

	b43_phy_lcn_deaf_mode(dev, true);

	if (lcn->spurmod) {
		b43_phy_write(dev, 0x942, 0x2);
		b43_phy_write(dev, 0x93b, 0x0);
		b43_phy_write(dev, 0x93c, 0x0);
		b43_phy_lcn_txrx_spur_avoidance_mode(dev, false);
	}

	if (f_kHz) {
		u32 bw;

		k = 1;
		do {
			bw = phy_bw * 1000 * k;
			num_samps = bw / abs(f_kHz);
			k++;
		} while ((num_samps * (u32)abs(f_kHz)) != bw);
	} else {
		num_samps = 2;
	}
	if (WARN_ON(num_samps > ARRAY_SIZE(data_buf)))
		num_samps = ARRAY_SIZE(data_buf);

	rot = ((f_kHz * 36) / (s32)phy_bw) / 100;

	for (t = 0; t < num_samps; t++) {
		struct cordic_iq samp = cordic_calc_iq(theta);
		u16 i_samp, q_samp;

		theta += rot;
		i_samp = (u16)(CORDIC_FLOAT(samp.i * max_val) & 0x3ff);
		q_samp = (u16)(CORDIC_FLOAT(samp.q * max_val) & 0x3ff);
		data_buf[t] = (i_samp << 10) | q_samp;
	}

	b43_lcn_phy_mod(dev, 0x6d6, 0x3, 0);
	b43_lcn_phy_mod(dev, 0x6da, 0x1 << 3, 0x1 << 3);

	b43_lcntab_write_bulk(dev, B43_LCNTAB32(B43_LCN_TBL_SAMPLEPLAY, 0),
			      num_samps, data_buf);

	b43_phy_lcn_run_samples(dev, num_samps, 0xffff, 0, iqcalmode);
}

static void b43_phy_lcn_stop_tx_tone(struct b43_wldev *dev)
{
	struct b43_phy_lcn *lcn = dev->phy.lcn;
	u16 playback_status;

	lcn->tx_tone_freq = 0;
	if (lcn->spurmod) {
		b43_phy_write(dev, 0x942, 0x7);
		b43_phy_write(dev, 0x93b, 0x2017);
		b43_phy_write(dev, 0x93c, 0x27c5);
		b43_phy_lcn_txrx_spur_avoidance_mode(dev, true);
	}

	playback_status = b43_phy_read(dev, 0x644);
	if (playback_status & (0x1 << 0)) {
		b43_phy_lcn_tx_pu(dev, false);
		b43_lcn_phy_mod(dev, 0x63f, 0x1 << 1, 0x1 << 1);
	} else if (playback_status & (0x1 << 1)) {
		b43_lcn_phy_mod(dev, 0x453, 0x1 << 15, 0);
	}

	b43_lcn_phy_mod(dev, 0x6d6, 0x3, 0x1);
	b43_lcn_phy_mod(dev, 0x6da, 0x1 << 3, 0);
	b43_lcn_phy_mod(dev, 0x6da, 0x1 << 7, 0);

	b43_radio_mask(dev, 0x112, 0xfff9);

	b43_phy_lcn_deaf_mode(dev, false);
}

static bool b43_phy_lcn_iqcal_wait(struct b43_wldev *dev)
{
	unsigned int delay_count = 0;

	while (b43_phy_read(dev, 0x451) & ((0x1 << 15) | (0x1 << 14))) {
		udelay(100);
		if (++delay_count > 10 * 500)
			break;
	}

	return !(b43_phy_read(dev, 0x451) & ((0x1 << 15) | (0x1 << 14)));
}

/*
 * wlc_lcnphy_tx_iqlo_loopback for radio 2064 at 2.4 GHz.
 * PHY rev 1 follows wl: it sets PHY 0x4d7 bits 0 and 6 and does not write
 * radio 0x012/0x036 or set radio 0x112 bits 1-2 (wl does the last only on
 * rev 0). Rev 0 keeps the brcmsmac sequence.
 */
static void b43_phy_lcn_tx_iqlo_loopback(struct b43_wldev *dev,
					 u16 *values_to_save)
{
	bool rev1 = dev->phy.rev == 1;
	int i;

	for (i = 0; i < ARRAY_SIZE(b43_lcn_iqlo_loopback_rf_regs); i++)
		values_to_save[i] =
			b43_radio_read(dev, b43_lcn_iqlo_loopback_rf_regs[i]);

	b43_lcn_phy_mod(dev, 0x44c, 0x1 << 12, 0x1 << 12);
	b43_lcn_phy_mod(dev, 0x44d, 0x1 << 14, 0x1 << 14);
	b43_lcn_phy_mod(dev, 0x44c, 0x1 << 11, 0x1 << 11);
	b43_lcn_phy_mod(dev, 0x44d, 0x1 << 13, 0);
	b43_lcn_phy_mod(dev, 0x43b, 0x1 << 1, 0x1 << 1);
	b43_lcn_phy_mod(dev, 0x43c, 0x1 << 1, 0);
	b43_lcn_phy_mod(dev, 0x43b, 0x1 << 0, 0x1 << 0);
	b43_lcn_phy_mod(dev, 0x43c, 0x1 << 0, 0);

	b43_radio_mask(dev, 0x03a, 0xf9);
	b43_radio_set(dev, 0x11a, 0x1);
	b43_radio_set(dev, 0x036, 0x01);
	b43_radio_set(dev, 0x11a, 0x18);
	udelay(20);

	b43_radio_set(dev, 0x03a, 0x3);
	udelay(20);

	b43_radio_write(dev, 0x025, 0xf);
	b43_lcn_radio_mod(dev, 0x028, 0x1e, 0x6 << 1);
	udelay(20);

	b43_radio_write(dev, 0x005, 0x8);
	b43_radio_set(dev, 0x112, 0x80);
	udelay(20);

	b43_radio_set(dev, 0x0ff, 0x10);
	b43_radio_set(dev, 0x11f, 0x44);
	udelay(20);

	b43_radio_set(dev, 0x00b, 0x7);
	b43_radio_set(dev, 0x113, 0x10);
	udelay(20);

	b43_radio_write(dev, 0x007, 0x1);
	udelay(20);

	/* vmid = 0x2a6 */
	b43_lcn_radio_mod(dev, 0x0fc, 0x3, 0x2);
	b43_radio_write(dev, 0x0fd, 0xa6);
	b43_radio_set(dev, 0x11f, 0x44);
	udelay(20);

	b43_radio_set(dev, 0x0ff, 0x10);
	udelay(20);

	if (rev1) {
		b43_lcn_phy_mod(dev, 0x4d7, 0x1 << 0, 0x1 << 0);
		b43_lcn_phy_mod(dev, 0x4d7, 0x1 << 6, 0x1 << 6);
	} else {
		b43_radio_write(dev, 0x012, 0x02);
		b43_radio_set(dev, 0x112, 0x06);
		b43_radio_write(dev, 0x036, 0x11);
	}
	b43_radio_write(dev, 0x059, 0xcc);
	b43_radio_write(dev, 0x05c, 0x2e);
	b43_radio_write(dev, 0x078, 0xd7);
	b43_radio_write(dev, 0x092, 0x15);
}

/*
 * brcmsmac clears all of PHY 0x44c here (and_phy_reg(pi, 0x44c, 0x0 >> 11)),
 * which drops every RF override. wl only clears the two loopback bits that
 * tx_iqlo_loopback set (11 and 12), so do that.
 */
static void b43_phy_lcn_tx_iqlo_loopback_cleanup(struct b43_wldev *dev,
						 const u16 *values_to_save)
{
	int i;

	b43_phy_mask(dev, 0x44c, 0xe7ff);
	b43_phy_mask(dev, 0x43b, 0xc);

	for (i = 0; i < ARRAY_SIZE(b43_lcn_iqlo_loopback_rf_regs); i++)
		b43_radio_write(dev, b43_lcn_iqlo_loopback_rf_regs[i],
				values_to_save[i]);
}

/*
 * wlc_lcnphy_tx_iqlo_cal, full calibration with explicit target gains.
 * brcmsmac also looks the gains up in tbl_iqcal_gainparams_lcnphy, but that
 * table has a single all-zero entry, so the lookup never changes anything.
 */
static void b43_phy_lcn_tx_iqlo_cal(struct b43_wldev *dev,
				    struct lcn_tx_gains *target_gains)
{
	static const u16 zero_coeffs[11];
	struct b43_phy_lcn *lcn = dev->phy.lcn;
	struct lcn_tx_gains old_gains;
	u16 values_to_save[ARRAY_SIZE(b43_lcn_iqlo_loopback_rf_regs)];
	u16 save_rxfe_clk, save_calib_clk, save_txpwrctrlrfctrl2, save_4d7;
	u16 tx_pwr_ctrl_old;
	bool tx_gain_override_old;
	unsigned int i;

	if (WARN_ON(b43_current_band(dev->wl) != NL80211_BAND_2GHZ))
		return;

	save_rxfe_clk = b43_phy_read(dev, 0x6db);
	save_calib_clk = b43_phy_read(dev, 0x6da);

	b43_phy_set(dev, 0x6da, 0x40);
	b43_phy_set(dev, 0x6db, 0x3);

	b43_lcn_tbl_write16(dev, B43_LCN_TBL_IQLOCAL, 64, zero_coeffs, 11);

	b43_phy_write(dev, 0x6da, 0xffff);
	b43_lcn_phy_mod(dev, 0x503, 0x1 << 3, 0x1 << 3);

	tx_pwr_ctrl_old = b43_phy_lcn_get_tx_pwr_ctrl(dev);
	b43_lcn_phy_mod(dev, 0x4a4, 0x1 << 12, 0x1 << 12);
	b43_phy_lcn_set_tx_pwr_ctrl(dev, B43_LCN_TX_PWR_CTRL_OFF);

	save_txpwrctrlrfctrl2 = b43_phy_read(dev, 0x4db);
	b43_lcn_phy_mod(dev, 0x4db, 0x3ff, 0x2a6);
	b43_lcn_phy_mod(dev, 0x4db, 0x7 << 12, 0x2 << 12);

	/* wl saves and restores 0x4d7 around the loopback */
	save_4d7 = b43_phy_read(dev, 0x4d7);
	b43_phy_lcn_tx_iqlo_loopback(dev, values_to_save);

	tx_gain_override_old = b43_phy_lcn_tx_gain_override_enabled(dev);
	if (tx_gain_override_old)
		b43_phy_lcn_get_tx_gain(dev, &old_gains);

	b43_phy_lcn_set_tx_gain(dev, target_gains);

	b43_phy_write(dev, 0x453, 0xaa9);
	b43_phy_write(dev, 0x93d, 0xc0);

	b43_lcn_tbl_write16(dev, B43_LCN_TBL_IQLOCAL, 0,
			    b43_lcn_iqcal_loft_gainladder,
			    ARRAY_SIZE(b43_lcn_iqcal_loft_gainladder));
	b43_lcn_tbl_write16(dev, B43_LCN_TBL_IQLOCAL, 32,
			    b43_lcn_iqcal_ir_gainladder,
			    ARRAY_SIZE(b43_lcn_iqcal_ir_gainladder));

	if (lcn->tx_tone_freq) {
		b43_phy_lcn_stop_tx_tone(dev);
		udelay(5);
	}
	b43_phy_lcn_start_tx_tone(dev, 3750, 88, true);

	b43_phy_write(dev, 0x6da, 0xffff);

	for (i = 0; i < ARRAY_SIZE(b43_lcn_iqlo_cal_cmds); i++) {
		u16 cal_type = (b43_lcn_iqlo_cal_cmds[i] & 0x0f00) >> 8;
		u16 zero_diq = 0, diq_start = 0;
		u16 best_coeffs[11];

		b43_phy_write(dev, 0x452, b43_lcn_iqlo_cal_cmd_nums[i]);

		if (cal_type == 3 || cal_type == 4) {
			b43_lcn_tbl_read16(dev, B43_LCN_TBL_IQLOCAL, 69,
					   &diq_start, 1);
			b43_lcn_tbl_write16(dev, B43_LCN_TBL_IQLOCAL, 69,
					    &zero_diq, 1);
		}

		b43_phy_write(dev, 0x451, b43_lcn_iqlo_cal_cmds[i]);

		if (!b43_phy_lcn_iqcal_wait(dev)) {
			b43dbg(dev->wl, "LCN TX IQ/LO cal timed out (step %u)\n",
			       i);
			goto cleanup;
		}

		b43_lcn_tbl_read16(dev, B43_LCN_TBL_IQLOCAL, 96, best_coeffs,
				   ARRAY_SIZE(best_coeffs));
		b43_lcn_tbl_write16(dev, B43_LCN_TBL_IQLOCAL, 64, best_coeffs,
				    ARRAY_SIZE(best_coeffs));

		if (cal_type == 3 || cal_type == 4)
			b43_lcn_tbl_write16(dev, B43_LCN_TBL_IQLOCAL, 69,
					    &diq_start, 1);
	}

	b43_lcn_tbl_read16(dev, B43_LCN_TBL_IQLOCAL, 96,
			   lcn->txiqlocal_bestcoeffs,
			   ARRAY_SIZE(lcn->txiqlocal_bestcoeffs));
	b43_lcn_tbl_write16(dev, B43_LCN_TBL_IQLOCAL, 80,
			    &lcn->txiqlocal_bestcoeffs[0], 4);
	b43_lcn_tbl_write16(dev, B43_LCN_TBL_IQLOCAL, 85,
			    &lcn->txiqlocal_bestcoeffs[5], 2);
	lcn->cal_done = true;

cleanup:
	/*
	 * wl stops the tone before restoring the radio registers; brcmsmac does
	 * it after, which leaves radio 0x112 bits 1-2 cleared.
	 */
	b43_phy_lcn_stop_tx_tone(dev);
	b43_phy_lcn_tx_iqlo_loopback_cleanup(dev, values_to_save);
	b43_phy_write(dev, 0x4d7, save_4d7);

	b43_phy_write(dev, 0x4db, save_txpwrctrlrfctrl2);
	b43_phy_write(dev, 0x453, 0);

	if (tx_gain_override_old)
		b43_phy_lcn_set_tx_gain(dev, &old_gains);
	if (tx_pwr_ctrl_old != B43_LCN_TX_PWR_CTRL_OFF)
		b43_lcn_phy_mod(dev, 0x4a4, B43_LCN_TX_PWR_CTRL_MASK,
				tx_pwr_ctrl_old);

	b43_phy_write(dev, 0x6da, save_calib_clk);
	b43_phy_write(dev, 0x6db, save_rxfe_clk);
}

/*
 * wlc_lcnphy_txpwrtbl_iqlo_cal, hardware path (PHY rev 1; wl takes the same
 * path for BCM4313 rev 1 and uses TX power index 30).
 * Writes the calibrated IQ/LO coefficients into every TX power table entry.
 * The caller restores the TX gains.
 */
static void b43_phy_lcn_txpwrtbl_iqlo_cal(struct b43_wldev *dev)
{
	struct b43_phy_lcn *lcn = dev->phy.lcn;
	struct lcn_tx_gains target_gains = {
		.gm_gain = 7, .pga_gain = 0, .pad_gain = 21, .dac_gain = 0,
	};
	u16 a, b, didq;
	u8 ei0, eq0, fi0, fq0;
	unsigned int idx;

	b43_phy_lcn_set_tx_pwr_ctrl(dev, B43_LCN_TX_PWR_CTRL_OFF);
	b43_phy_lcn_set_tx_gain(dev, &target_gains);

	b43_phy_lcn_set_tx_pwr_by_index(dev, 30);
	b43_phy_lcn_tx_iqlo_cal(dev, &target_gains);

	b43_phy_lcn_get_radio_loft(dev, &ei0, &eq0, &fi0, &fq0);
	if (abs((s8)fi0) == 15 && abs((s8)fq0) == 15) {
		/* Radio LO correction railed; retry at lower gain */
		target_gains.gm_gain = 7;
		target_gains.pga_gain = 0;
		target_gains.pad_gain = 30;
		target_gains.dac_gain = 0;
		lcn->cal_done = false;
		b43_phy_lcn_set_tx_pwr_by_index(dev, 16);
		b43_phy_lcn_tx_iqlo_cal(dev, &target_gains);
		b43_phy_lcn_get_radio_loft(dev, &ei0, &eq0, &fi0, &fq0);
	}

	/* Don't spread partial results from a timed-out calibration */
	if (!lcn->cal_done)
		return;

	b43_phy_lcn_get_tx_iqcc(dev, &a, &b);
	didq = b43_phy_lcn_get_tx_locc(dev);

	for (idx = 0; idx < 128; idx++) {
		u32 off = B43_LCNTAB32(B43_LCN_TBL_TXPWRCTL,
				       B43_LCN_TXPWRCTL_IQ_OFFSET + idx);
		u32 val = b43_lcntab_read(dev, off);

		val = (val & 0xfff00000) | ((u32)(a & 0x3ff) << 10) |
		      (b & 0x3ff);
		b43_lcntab_write(dev, off, val);
		b43_lcntab_write(dev, B43_LCNTAB32(B43_LCN_TBL_TXPWRCTL,
				 B43_LCN_TXPWRCTL_LO_OFFSET + idx), didq);
	}

	lcn->txiqlocal_a = a;
	lcn->txiqlocal_b = b;
	lcn->txiqlocal_didq = didq;
	lcn->txiqlocal_ei0 = ei0;
	lcn->txiqlocal_eq0 = eq0;
	lcn->txiqlocal_fi0 = fi0;
	lcn->txiqlocal_fq0 = fq0;
}

static void b43_phy_lcn_set_rx_iq_comp(struct b43_wldev *dev, u16 a, u16 b)
{
	b43_lcn_phy_mod(dev, 0x645, 0x3ff, a);
	b43_lcn_phy_mod(dev, 0x646, 0x3ff, b);
	b43_lcn_phy_mod(dev, 0x647, 0x3ff, a);
	b43_lcn_phy_mod(dev, 0x648, 0x3ff, b);
	b43_lcn_phy_mod(dev, 0x649, 0x3ff, a);
	b43_lcn_phy_mod(dev, 0x64a, 0x3ff, b);
}

struct b43_lcn_iq_est {
	s32 iq_prod;
	u32 i_pwr;
	u32 q_pwr;
};

static bool b43_phy_lcn_rx_iq_est(struct b43_wldev *dev, u16 num_samps,
				  u8 wait_time, struct b43_lcn_iq_est *iq_est)
{
	int wait_count = 0;
	bool result = true;

	b43_lcn_phy_mod(dev, 0x6da, 0x1 << 5, 0x1 << 5);
	b43_lcn_phy_mod(dev, 0x410, 0x1 << 3, 0);
	b43_lcn_phy_mod(dev, 0x482, 0xffff, num_samps);
	b43_lcn_phy_mod(dev, 0x481, 0xff, wait_time);
	b43_lcn_phy_mod(dev, 0x481, 0x1 << 8, 0);
	b43_lcn_phy_mod(dev, 0x481, 0x1 << 9, 0x1 << 9);

	while (b43_phy_read(dev, 0x481) & (0x1 << 9)) {
		if (wait_count > 10 * 500) {
			result = false;
			goto cleanup;
		}
		udelay(100);
		wait_count++;
	}

	iq_est->iq_prod = ((u32)b43_phy_read(dev, 0x483) << 16) |
			  b43_phy_read(dev, 0x484);
	iq_est->i_pwr = ((u32)b43_phy_read(dev, 0x485) << 16) |
			b43_phy_read(dev, 0x486);
	iq_est->q_pwr = ((u32)b43_phy_read(dev, 0x487) << 16) |
			b43_phy_read(dev, 0x488);

cleanup:
	b43_lcn_phy_mod(dev, 0x410, 0x1 << 3, 0x1 << 3);
	b43_lcn_phy_mod(dev, 0x6da, 0x1 << 5, 0);

	return result;
}

static int b43_lcn_nbits(s32 value)
{
	u32 abs_val = abs(value);
	int nbits = 0;

	while ((abs_val >> nbits) > 0)
		nbits++;

	return nbits;
}

/*
 * wlc_lcnphy_calc_rx_iq_comp. brcmsmac returns early (skipping cleanup and
 * leaving the compensation zeroed) on two division-by-zero guards; here those
 * cases go through cleanup and keep the previous compensation instead.
 */
static bool b43_phy_lcn_calc_rx_iq_comp(struct b43_wldev *dev, u16 num_samps)
{
	struct b43_phy_lcn *lcn = dev->phy.lcn;
	struct b43_lcn_iq_est iq_est = {};
	u16 a0_new, b0_new;
	s32 a, b, temp, iq;
	s16 iq_nbits, qq_nbits, arsh, brsh;
	u32 ii, qq;
	bool result;

	a0_new = b43_phy_read(dev, 0x645) & 0x3ff;
	b0_new = b43_phy_read(dev, 0x646) & 0x3ff;
	b43_lcn_phy_mod(dev, 0x6d1, 0x1 << 2, 0);
	b43_lcn_phy_mod(dev, 0x64b, 0x1 << 6, 0x1 << 6);

	b43_phy_lcn_set_rx_iq_comp(dev, 0, 0);

	result = b43_phy_lcn_rx_iq_est(dev, num_samps, 32, &iq_est);
	if (!result)
		goto cleanup;

	iq = iq_est.iq_prod;
	ii = iq_est.i_pwr;
	qq = iq_est.q_pwr;

	if ((ii + qq) < 2) {
		result = false;
		goto cleanup;
	}

	iq_nbits = b43_lcn_nbits(iq);
	qq_nbits = b43_lcn_nbits(qq);

	arsh = 10 - (30 - iq_nbits);
	if (arsh >= 0) {
		a = (-(iq << (30 - iq_nbits)) + (ii >> (1 + arsh)));
		temp = (s32)(ii >> arsh);
	} else {
		a = (-(iq << (30 - iq_nbits)) + (ii << (-1 - arsh)));
		temp = (s32)(ii << -arsh);
	}
	if (temp == 0) {
		result = false;
		goto cleanup;
	}
	a /= temp;

	brsh = qq_nbits - 31 + 20;
	b = (qq << (31 - qq_nbits));
	if (brsh >= 0)
		temp = (s32)(ii >> brsh);
	else
		temp = (s32)(ii << -brsh);
	if (temp == 0) {
		result = false;
		goto cleanup;
	}
	b /= temp;
	b -= a * a;
	if (b < 0) {
		/* Noisy estimate; int_sqrt of a negative would be garbage */
		result = false;
		goto cleanup;
	}
	b = (s32)int_sqrt((unsigned long)b);
	b -= (1 << 10);
	a0_new = (u16)(a & 0x3ff);
	b0_new = (u16)(b & 0x3ff);

cleanup:
	b43_phy_lcn_set_rx_iq_comp(dev, a0_new, b0_new);
	b43_lcn_phy_mod(dev, 0x64b, 0x1 << 0, 0x1 << 0);
	b43_lcn_phy_mod(dev, 0x64b, 0x1 << 3, 0x1 << 3);

	lcn->rxiqcal_a0 = a0_new;
	lcn->rxiqcal_b0 = b0_new;

	return result;
}

/* wlc_lcnphy_rx_gain_override_enable, PHY rev < 2, 2.4 GHz */
static void b43_phy_lcn_rx_gain_override_enable(struct b43_wldev *dev,
						bool enable)
{
	u16 ebit = enable ? 1 : 0;

	b43_lcn_phy_mod(dev, 0x4b0, 0x1 << 8, ebit << 8);
	b43_lcn_phy_mod(dev, 0x44c, 0x1 << 0, ebit << 0);
	b43_lcn_phy_mod(dev, 0x44c, 0x1 << 4, ebit << 4);
	b43_lcn_phy_mod(dev, 0x44c, 0x1 << 6, ebit << 6);
	b43_lcn_phy_mod(dev, 0x4b0, 0x1 << 5, ebit << 5);
	b43_lcn_phy_mod(dev, 0x4b0, 0x1 << 6, ebit << 6);
	b43_lcn_phy_mod(dev, 0x4b0, 0x1 << 10, ebit << 10);
	b43_lcn_phy_mod(dev, 0x4e5, 0x1 << 3, ebit << 3);
}

/* wlc_lcnphy_set_rx_gain_by_distribution, PHY rev < 2 */
static void b43_phy_lcn_set_rx_gain_by_distribution(struct b43_wldev *dev,
						    u16 trsw, u16 ext_lna,
						    u16 biq2, u16 biq1,
						    u16 tia, u16 lna2, u16 lna1)
{
	u16 gain0_15, gain16_19;

	gain16_19 = biq2 & 0xf;
	gain0_15 = ((biq1 & 0xf) << 12) | ((tia & 0xf) << 8) |
		   ((lna2 & 0x3) << 6) | ((lna2 & 0x3) << 4) |
		   ((lna1 & 0x3) << 2) | ((lna1 & 0x3) << 0);

	b43_lcn_phy_mod(dev, 0x4b6, 0xffff, gain0_15);
	b43_lcn_phy_mod(dev, 0x4b7, 0xf, gain16_19);
	b43_lcn_phy_mod(dev, 0x4b1, 0x3 << 11, lna1 << 11);
	b43_lcn_phy_mod(dev, 0x4b1, 0x1 << 9, ext_lna << 9);
	b43_lcn_phy_mod(dev, 0x4b1, 0x1 << 10, ext_lna << 10);
	b43_lcn_phy_mod(dev, 0x44d, 0x1 << 0, (!trsw) << 0);
}

static bool b43_phy_lcn_rx_iq_cal_gain(struct b43_wldev *dev, u16 biq1_gain,
				       u16 tia_gain, u16 lna2_gain)
{
	struct b43_lcn_iq_est iq_est_h, iq_est_l;
	u32 i_thresh_l, q_thresh_l, i_thresh_h, q_thresh_h;

	b43_phy_lcn_set_rx_gain_by_distribution(dev, 0, 0, 0, biq1_gain,
						tia_gain, lna2_gain, 0);
	b43_phy_lcn_rx_gain_override_enable(dev, true);

	b43_phy_lcn_start_tx_tone(dev, 2000, 40 >> 1, false);
	udelay(500);
	b43_radio_write(dev, 0x112, 0);
	if (!b43_phy_lcn_rx_iq_est(dev, 1024, 32, &iq_est_l))
		return false;

	b43_phy_lcn_start_tx_tone(dev, 2000, 40, false);
	udelay(500);
	b43_radio_write(dev, 0x112, 0);
	if (!b43_phy_lcn_rx_iq_est(dev, 1024, 32, &iq_est_h))
		return false;

	i_thresh_l = iq_est_l.i_pwr << 1;
	i_thresh_h = (iq_est_l.i_pwr << 2) + iq_est_l.i_pwr;
	q_thresh_l = iq_est_l.q_pwr << 1;
	q_thresh_h = (iq_est_l.q_pwr << 2) + iq_est_l.q_pwr;

	return iq_est_h.i_pwr > i_thresh_l && iq_est_h.i_pwr < i_thresh_h &&
	       iq_est_h.q_pwr > q_thresh_l && iq_est_h.q_pwr < q_thresh_h;
}

/*
 * wlc_lcnphy_rx_iq_cal (module 1: measure). brcmsmac restores PHY 0x44c from
 * the saved value of 0x44d; wl restores 0x44c from its own saved value, which
 * is what is done here.
 */
static bool b43_phy_lcn_rx_iq_cal(struct b43_wldev *dev, bool tx_switch,
				  bool rx_switch, int tx_gain_idx)
{
	u16 values_to_save[ARRAY_SIZE(b43_lcn_rxiq_cal_rf_regs)];
	u16 core1txcontrol_old, rfoverride0_old, rfoverrideval0_old;
	u16 rfoverride2_old, rfoverride2val_old, rfoverride3_old;
	u16 rfoverride3val_old, rfoverride4_old, rfoverride4val_old;
	u16 afectrlovr_old, afectrlovrval_old;
	u16 old_calib_clk, old_rxfe_clk;
	int tia_gain, lna2_gain, biq1_gain;
	bool result = false;
	int i;

	b43_phy_lcn_set_tx_pwr_ctrl(dev, B43_LCN_TX_PWR_CTRL_OFF);

	for (i = 0; i < ARRAY_SIZE(b43_lcn_rxiq_cal_rf_regs); i++)
		values_to_save[i] =
			b43_radio_read(dev, b43_lcn_rxiq_cal_rf_regs[i]);

	core1txcontrol_old = b43_phy_read(dev, 0x631);
	b43_phy_set(dev, 0x631, 0x0015);

	rfoverride0_old = b43_phy_read(dev, 0x44c);
	rfoverrideval0_old = b43_phy_read(dev, 0x44d);
	rfoverride2_old = b43_phy_read(dev, 0x4b0);
	rfoverride2val_old = b43_phy_read(dev, 0x4b1);
	rfoverride3_old = b43_phy_read(dev, 0x4f9);
	rfoverride3val_old = b43_phy_read(dev, 0x4fa);
	rfoverride4_old = b43_phy_read(dev, 0x938);
	rfoverride4val_old = b43_phy_read(dev, 0x939);
	afectrlovr_old = b43_phy_read(dev, 0x43b);
	afectrlovrval_old = b43_phy_read(dev, 0x43c);
	old_calib_clk = b43_phy_read(dev, 0x6da);
	old_rxfe_clk = b43_phy_read(dev, 0x6db);

	b43_phy_lcn_set_tx_pwr_by_index(dev, tx_gain_idx);

	b43_lcn_phy_mod(dev, 0x4f9, 0x1 << 0, 0x1 << 0);
	b43_lcn_phy_mod(dev, 0x4fa, 0x1 << 0, 0);
	b43_lcn_phy_mod(dev, 0x43b, 0x1 << 1, 0x1 << 1);
	b43_lcn_phy_mod(dev, 0x43c, 0x1 << 1, 0);

	b43_radio_write(dev, 0x116, 0x06);
	b43_radio_write(dev, 0x12c, 0x07);
	b43_radio_write(dev, 0x06a, 0xd3);
	b43_radio_write(dev, 0x098, 0x03);
	b43_radio_write(dev, 0x00b, 0x7);
	b43_lcn_radio_mod(dev, 0x113, 0x1 << 4, 0x1 << 4);
	b43_radio_write(dev, 0x01d, 0x01);
	b43_radio_write(dev, 0x114, 0x01);
	b43_radio_write(dev, 0x02e, 0x10);
	b43_radio_write(dev, 0x12a, 0x08);

	b43_lcn_phy_mod(dev, 0x938, 0x1 << 0, 0x1 << 0);
	b43_lcn_phy_mod(dev, 0x939, 0x1 << 0, 0);
	b43_lcn_phy_mod(dev, 0x938, 0x1 << 1, 0x1 << 1);
	b43_lcn_phy_mod(dev, 0x939, 0x1 << 1, 0x1 << 1);
	b43_lcn_phy_mod(dev, 0x938, 0x1 << 2, 0x1 << 2);
	b43_lcn_phy_mod(dev, 0x939, 0x1 << 2, 0x1 << 2);
	b43_lcn_phy_mod(dev, 0x938, 0x1 << 3, 0x1 << 3);
	b43_lcn_phy_mod(dev, 0x939, 0x1 << 3, 0x1 << 3);
	b43_lcn_phy_mod(dev, 0x938, 0x1 << 5, 0x1 << 5);
	b43_lcn_phy_mod(dev, 0x939, 0x1 << 5, 0);

	b43_lcn_phy_mod(dev, 0x43b, 0x1 << 0, 0x1 << 0);
	b43_lcn_phy_mod(dev, 0x43c, 0x1 << 0, 0);

	b43_phy_write(dev, 0x6da, 0xffff);
	b43_phy_set(dev, 0x6db, 0x3);

	b43_phy_lcn_set_trsw_override(dev, tx_switch, rx_switch);

	/* Use the first gain setting that gives a clean measurement */
	for (lna2_gain = 3; lna2_gain >= 0; lna2_gain--) {
		for (tia_gain = 4; tia_gain >= 0; tia_gain--) {
			for (biq1_gain = 6; biq1_gain >= 0; biq1_gain--) {
				if (!b43_phy_lcn_rx_iq_cal_gain(dev, biq1_gain,
								tia_gain,
								lna2_gain))
					continue;
				result = b43_phy_lcn_calc_rx_iq_comp(dev, 1024);
				goto stop_tone;
			}
		}
	}

stop_tone:
	b43_phy_lcn_stop_tx_tone(dev);

	b43_phy_write(dev, 0x631, core1txcontrol_old);
	b43_phy_write(dev, 0x44c, rfoverride0_old);
	b43_phy_write(dev, 0x44d, rfoverrideval0_old);
	b43_phy_write(dev, 0x4b0, rfoverride2_old);
	b43_phy_write(dev, 0x4b1, rfoverride2val_old);
	b43_phy_write(dev, 0x4f9, rfoverride3_old);
	b43_phy_write(dev, 0x4fa, rfoverride3val_old);
	b43_phy_write(dev, 0x938, rfoverride4_old);
	b43_phy_write(dev, 0x939, rfoverride4val_old);
	b43_phy_write(dev, 0x43b, afectrlovr_old);
	b43_phy_write(dev, 0x43c, afectrlovrval_old);
	b43_phy_write(dev, 0x6da, old_calib_clk);
	b43_phy_write(dev, 0x6db, old_rxfe_clk);

	b43_phy_lcn_clear_trsw_override(dev);
	b43_lcn_phy_mod(dev, 0x44c, 0x1 << 2, 0);

	for (i = 0; i < ARRAY_SIZE(b43_lcn_rxiq_cal_rf_regs); i++)
		b43_radio_write(dev, b43_lcn_rxiq_cal_rf_regs[i],
				values_to_save[i]);

	b43_phy_lcn_rx_gain_override_enable(dev, false);

	return result;
}

/*
 * Full calibration, in wl's order (wl: wlc_lcnphy_calib_modes(pi, 8) at PHY
 * init for BCM4313; brcmsmac: wlc_lcnphy_periodic_cal).
 *
 * Unlike brcmsmac and wl, which restore a TX power *index* afterwards, b43
 * drives LCN with fixed TX gains. Restoring an index would change the output
 * power, so the exact gains are saved and put back, and only the calibrated
 * IQ/LO coefficients are kept.
 */
static void b43_phy_lcn_calibrate(struct b43_wldev *dev)
{
	struct b43_phy_lcn *lcn = dev->phy.lcn;
	struct lcn_tx_gains saved_gains;
	u16 saved_pa_gain, saved_rfpower, saved_pwrctrl;
	u16 saved_iqcc_a, saved_iqcc_b, saved_locc;
	u8 saved_bbmult;
	bool rx_ok;

	if (!b43_lcn_cal)
		return;
	if (b43_current_band(dev->wl) != NL80211_BAND_2GHZ)
		return;
	if (dev->phy.rev != 1) {
		/*
		 * Rev 0 needs brcmsmac's software TX IQ/LO calibration, which
		 * samples through MAC core registers. Not ported yet.
		 */
		b43info(dev->wl, "LCN-PHY rev %u: calibration not supported yet, skipping\n",
			dev->phy.rev);
		return;
	}

	b43_mac_suspend(dev);

	b43_phy_lcn_get_tx_gain(dev, &saved_gains);
	saved_pa_gain = b43_phy_lcn_get_pa_gain(dev);
	saved_bbmult = b43_phy_lcn_get_bbmult(dev);
	saved_rfpower = b43_phy_read(dev, 0x6a6);
	saved_pwrctrl = b43_phy_lcn_get_tx_pwr_ctrl(dev);
	b43_phy_lcn_get_tx_iqcc(dev, &saved_iqcc_a, &saved_iqcc_b);
	saved_locc = b43_phy_lcn_get_tx_locc(dev);

	b43_phy_lcn_deaf_mode(dev, true);

	/* wl zeroes the current TX LO and IQ correction before calibrating */
	b43_phy_lcn_set_tx_locc(dev, 0);
	b43_phy_lcn_set_tx_iqcc(dev, 0, 0);

	lcn->cal_done = false;
	b43_phy_lcn_txpwrtbl_iqlo_cal(dev);
	rx_ok = b43_phy_lcn_rx_iq_cal(dev, true, false, 40);

	/* Put b43's TX power back exactly, with the new IQ/LO correction */
	b43_phy_lcn_set_tx_gain(dev, &saved_gains);
	b43_phy_lcn_set_pa_gain(dev, saved_pa_gain);
	b43_phy_lcn_set_bbmult(dev, saved_bbmult);
	b43_phy_write(dev, 0x6a6, saved_rfpower);
	if (lcn->cal_done) {
		b43_phy_lcn_set_tx_iqcc(dev, lcn->txiqlocal_a,
					lcn->txiqlocal_b);
		b43_phy_lcn_set_tx_locc(dev, lcn->txiqlocal_didq);
	} else {
		/* Calibration failed: keep the correction we had before */
		b43_phy_lcn_set_tx_iqcc(dev, saved_iqcc_a, saved_iqcc_b);
		b43_phy_lcn_set_tx_locc(dev, saved_locc);
	}
	if (saved_pwrctrl != B43_LCN_TX_PWR_CTRL_OFF)
		b43_lcn_phy_mod(dev, 0x4a4, B43_LCN_TX_PWR_CTRL_MASK,
				saved_pwrctrl);

	b43_phy_lcn_deaf_mode(dev, false);

	b43_mac_enable(dev);

	b43dbg(dev->wl,
	       "LCN cal: tx %s (a=0x%03x b=0x%03x didq=0x%04x), rx %s (a0=0x%03x b0=0x%03x)\n",
	       lcn->cal_done ? "ok" : "FAILED", lcn->txiqlocal_a,
	       lcn->txiqlocal_b, lcn->txiqlocal_didq,
	       rx_ok ? "ok" : "FAILED", lcn->rxiqcal_a0, lcn->rxiqcal_b0);
	if (!lcn->cal_done || !rx_ok)
		b43warn(dev->wl, "LCN-PHY calibration incomplete (tx %s, rx %s)\n",
			lcn->cal_done ? "ok" : "failed",
			rx_ok ? "ok" : "failed");
}

/**************************************************
 * Channel switching ops.
 **************************************************/

/* wlc_lcnphy_set_chanspec_tweaks */
static void b43_phy_lcn_set_channel_tweaks(struct b43_wldev *dev, int channel)
{
	struct bcma_drv_cc *cc = &dev->dev->bdev->bus->drv_cc;

	b43_phy_maskset(dev, 0x448, ~0x300, (channel == 14) ? 0x200 : 0x100);

	if (channel == 1 || channel == 2 || channel == 3 || channel == 4 ||
	    channel == 9 || channel == 10 || channel == 11 || channel == 12) {
		bcma_chipco_pll_write(cc, 0x2, 0x03000c04);
		bcma_chipco_pll_maskset(cc, 0x3, 0x00ffffff, 0x0);
		bcma_chipco_pll_write(cc, 0x4, 0x200005c0);

		bcma_cc_set32(cc, BCMA_CC_PMU_CTL, 0x400);

		b43_phy_write(dev, 0x942, 0);

		dev->phy.lcn->spurmod = false;
		b43_phy_lcn_txrx_spur_avoidance_mode(dev, false);
		b43_phy_maskset(dev, 0x424, (u16) ~0xff00, 0x1b00);
		b43_phy_write(dev, 0x425, 0x5907);
	} else {
		bcma_chipco_pll_write(cc, 0x2, 0x03140c04);
		bcma_chipco_pll_maskset(cc, 0x3, 0x00ffffff, 0x333333);
		bcma_chipco_pll_write(cc, 0x4, 0x202c2820);

		bcma_cc_set32(cc, BCMA_CC_PMU_CTL, 0x400);

		b43_phy_write(dev, 0x942, 0);

		dev->phy.lcn->spurmod = true;
		b43_phy_lcn_txrx_spur_avoidance_mode(dev, true);
		b43_phy_maskset(dev, 0x424, (u16) ~0xff00, 0x1f00);
		b43_phy_write(dev, 0x425, 0x590a);
	}

	b43_phy_set(dev, 0x44a, 0x44);
	b43_phy_write(dev, 0x44a, 0x80);
}

/* wlc_phy_chanspec_set_lcnphy */
static int b43_phy_lcn_set_channel(struct b43_wldev *dev,
				   struct ieee80211_channel *channel,
				   enum nl80211_channel_type channel_type)
{
	static const u16 sfo_cfg[14][2] = {
		{965, 1087}, {967, 1085}, {969, 1082}, {971, 1080}, {973, 1078},
		{975, 1076}, {977, 1073}, {979, 1071}, {981, 1069}, {983, 1067},
		{985, 1065}, {987, 1063}, {989, 1060}, {994, 1055},
	};

	b43_phy_lcn_set_channel_tweaks(dev, channel->hw_value);

	b43_phy_set(dev, 0x44a, 0x44);
	b43_phy_write(dev, 0x44a, 0x80);

	b43_radio_2064_channel_setup(dev);
	mdelay(1);

	b43_phy_lcn_afe_set_unset(dev);

	b43_phy_write(dev, 0x657, sfo_cfg[channel->hw_value - 1][0]);
	b43_phy_write(dev, 0x658, sfo_cfg[channel->hw_value - 1][1]);

	if (channel->hw_value == 14) {
		b43_phy_maskset(dev, 0x448, ~(0x3 << 8), (2) << 8);
		b43_phy_lcn_load_tx_iir_cck_filter(dev, 3);
	} else {
		b43_phy_maskset(dev, 0x448, ~(0x3 << 8), (1) << 8);
		/* brcmsmac uses filter_type 2, we follow wl with 25 */
		b43_phy_lcn_load_tx_iir_cck_filter(dev, 25);
	}
	/* brcmsmac uses filter_type 2, we follow wl with 0 */
	b43_phy_lcn_load_tx_iir_ofdm_filter(dev, 0);

	b43_phy_maskset(dev, 0x4eb, ~(0x7 << 3), 0x1 << 3);

	return 0;
}

/**************************************************
 * Basic PHY ops.
 **************************************************/

static int b43_phy_lcn_op_allocate(struct b43_wldev *dev)
{
	struct b43_phy_lcn *phy_lcn;

	phy_lcn = kzalloc_obj(*phy_lcn);
	if (!phy_lcn)
		return -ENOMEM;
	dev->phy.lcn = phy_lcn;

	return 0;
}

static void b43_phy_lcn_op_free(struct b43_wldev *dev)
{
	struct b43_phy *phy = &dev->phy;
	struct b43_phy_lcn *phy_lcn = phy->lcn;

	kfree(phy_lcn);
	phy->lcn = NULL;
}

static void b43_phy_lcn_op_prepare_structs(struct b43_wldev *dev)
{
	struct b43_phy *phy = &dev->phy;
	struct b43_phy_lcn *phy_lcn = phy->lcn;

	memset(phy_lcn, 0, sizeof(*phy_lcn));
}

/* wlc_phy_init_lcnphy */
static int b43_phy_lcn_op_init(struct b43_wldev *dev)
{
	struct bcma_drv_cc *cc = &dev->dev->bdev->bus->drv_cc;

	b43_phy_set(dev, 0x44a, 0x80);
	b43_phy_mask(dev, 0x44a, 0x7f);
	b43_phy_set(dev, 0x6d1, 0x80);
	b43_phy_write(dev, 0x6d0, 0x7);

	b43_phy_lcn_afe_set_unset(dev);

	b43_phy_write(dev, 0x60a, 0xa0);
	b43_phy_write(dev, 0x46a, 0x19);
	b43_phy_maskset(dev, 0x663, 0xFF00, 0x64);

	b43_phy_lcn_tables_init(dev);

	b43_phy_lcn_rev0_baseband_init(dev);
	b43_phy_lcn_bu_tweaks(dev);

	if (dev->phy.radio_ver == 0x2064)
		b43_radio_2064_init(dev);
	else
		B43_WARN_ON(1);

	if (b43_current_band(dev->wl) == NL80211_BAND_2GHZ)
		b43_phy_lcn_tx_pwr_ctl_init(dev);

	b43_switch_channel(dev, dev->phy.channel);

	bcma_chipco_regctl_maskset(cc, 0, 0xf, 0x9);
	bcma_chipco_chipctl_maskset(cc, 0, 0, 0x03cddddd);

	/* TODO */

	b43_phy_set(dev, 0x448, 0x4000);
	udelay(100);
	b43_phy_mask(dev, 0x448, ~0x4000);

	/* wl and brcmsmac both run a full calibration at the end of PHY init */
	b43_phy_lcn_calibrate(dev);

	return 0;
}

static void b43_phy_lcn_op_software_rfkill(struct b43_wldev *dev,
					bool blocked)
{
	if (b43_read32(dev, B43_MMIO_MACCTL) & B43_MACCTL_ENABLED)
		b43err(dev->wl, "MAC not suspended\n");

	if (blocked) {
		b43_phy_mask(dev, B43_PHY_LCN_RF_CTL2, ~0x7c00);
		b43_phy_set(dev, B43_PHY_LCN_RF_CTL1, 0x1f00);

		b43_phy_mask(dev, B43_PHY_LCN_RF_CTL5, ~0x7f00);
		b43_phy_mask(dev, B43_PHY_LCN_RF_CTL4, ~0x2);
		b43_phy_set(dev, B43_PHY_LCN_RF_CTL3, 0x808);

		b43_phy_mask(dev, B43_PHY_LCN_RF_CTL7, ~0x8);
		b43_phy_set(dev, B43_PHY_LCN_RF_CTL6, 0x8);
	} else {
		b43_phy_mask(dev, B43_PHY_LCN_RF_CTL1, ~0x1f00);
		b43_phy_mask(dev, B43_PHY_LCN_RF_CTL3, ~0x808);
		b43_phy_mask(dev, B43_PHY_LCN_RF_CTL6, ~0x8);
	}
}

static void b43_phy_lcn_op_switch_analog(struct b43_wldev *dev, bool on)
{
	if (on) {
		b43_phy_mask(dev, B43_PHY_LCN_AFE_CTL1, ~0x7);
	} else {
		b43_phy_set(dev, B43_PHY_LCN_AFE_CTL2, 0x7);
		b43_phy_set(dev, B43_PHY_LCN_AFE_CTL1, 0x7);
	}
}

static int b43_phy_lcn_op_switch_channel(struct b43_wldev *dev,
					unsigned int new_channel)
{
	struct ieee80211_channel *channel = dev->wl->hw->conf.chandef.chan;
	enum nl80211_channel_type channel_type =
		cfg80211_get_chandef_type(&dev->wl->hw->conf.chandef);

	if (b43_current_band(dev->wl) == NL80211_BAND_2GHZ) {
		if ((new_channel < 1) || (new_channel > 14))
			return -EINVAL;
	} else {
		return -EINVAL;
	}

	return b43_phy_lcn_set_channel(dev, channel, channel_type);
}

static unsigned int b43_phy_lcn_op_get_default_chan(struct b43_wldev *dev)
{
	if (b43_current_band(dev->wl) == NL80211_BAND_2GHZ)
		return 1;
	return 36;
}

static enum b43_txpwr_result
b43_phy_lcn_op_recalc_txpower(struct b43_wldev *dev, bool ignore_tssi)
{
	return B43_TXPWR_RES_DONE;
}

static void b43_phy_lcn_op_adjust_txpower(struct b43_wldev *dev)
{
}

/**************************************************
 * R/W ops.
 **************************************************/

static void b43_phy_lcn_op_maskset(struct b43_wldev *dev, u16 reg, u16 mask,
				   u16 set)
{
	b43_write16f(dev, B43_MMIO_PHY_CONTROL, reg);
	b43_write16(dev, B43_MMIO_PHY_DATA,
		    (b43_read16(dev, B43_MMIO_PHY_DATA) & mask) | set);
}

static u16 b43_phy_lcn_op_radio_read(struct b43_wldev *dev, u16 reg)
{
	/* LCN-PHY needs 0x200 for read access */
	reg |= 0x200;

	b43_write16f(dev, B43_MMIO_RADIO24_CONTROL, reg);
	return b43_read16(dev, B43_MMIO_RADIO24_DATA);
}

static void b43_phy_lcn_op_radio_write(struct b43_wldev *dev, u16 reg,
				       u16 value)
{
	b43_write16f(dev, B43_MMIO_RADIO24_CONTROL, reg);
	b43_write16(dev, B43_MMIO_RADIO24_DATA, value);
}

/**************************************************
 * PHY ops struct.
 **************************************************/

const struct b43_phy_operations b43_phyops_lcn = {
	.allocate		= b43_phy_lcn_op_allocate,
	.free			= b43_phy_lcn_op_free,
	.prepare_structs	= b43_phy_lcn_op_prepare_structs,
	.init			= b43_phy_lcn_op_init,
	.phy_maskset		= b43_phy_lcn_op_maskset,
	.radio_read		= b43_phy_lcn_op_radio_read,
	.radio_write		= b43_phy_lcn_op_radio_write,
	.software_rfkill	= b43_phy_lcn_op_software_rfkill,
	.switch_analog		= b43_phy_lcn_op_switch_analog,
	.switch_channel		= b43_phy_lcn_op_switch_channel,
	.get_default_chan	= b43_phy_lcn_op_get_default_chan,
	.recalc_txpower		= b43_phy_lcn_op_recalc_txpower,
	.adjust_txpower		= b43_phy_lcn_op_adjust_txpower,
};
