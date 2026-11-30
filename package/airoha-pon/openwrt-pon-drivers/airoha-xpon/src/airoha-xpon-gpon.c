// SPDX-License-Identifier: GPL-2.0-only
/*
 * AN7581 G.984 GPON line support for airoha-xpon.
 * Ported for the Gemtek XG2010G by Orangeyoo@50848.
 *
 * The MAC programming, activation sequencing and AN7581 constants follow the
 * Sirherobrine23 airoha_kernel GPON port of the vendor xpon_1g stack. PMA and
 * SerDes bring-up use the pon_pcs GPON profile; this file drives the GEPON
 * digital PHY (polled, its interrupt enable is never written on AN7581), the
 * GPON MAC, the PLOAM FSM and the T-CONT/GEM/OMCC tables.
 */

#include <airoha-pon-frontend.h>
#include <linux/airoha-eth.h>
#include <linux/bitfield.h>
#include <linux/delay.h>
#include <linux/iopoll.h>
#include <linux/netdevice.h>
#include <linux/pcs/pcs-airoha.h>
#include <linux/random.h>
#include <linux/regmap.h>
#include <linux/seq_file.h>
#include <linux/unaligned.h>
#include <linux/workqueue.h>

#include "airoha-xpon-private.h"
#include "airoha-xpon-omci.h"

/* Shared GEPON digital PHY registers (see airoha-xpon-epon.c). */
#define AIROHA_GPON_PHY_SET10           0x0124
#define AIROHA_GPON_PHY_SET10_GPON      BIT(31)
#define AIROHA_GPON_PHY_STA1            0x0130
#define AIROHA_GPON_PHY_STA1_STATE      GENMASK(20, 18)
#define AIROHA_GPON_PHY_STA1_READY      6
#define AIROHA_GPON_PHY_XPON_SETTING    0x0138
#define AIROHA_GPON_PHY_TRANS_STATUS    0x05e0
#define AIROHA_GPON_PHY_TRANS_LOS       BIT(0)

#define AIROHA_GPON_CMD_TIMEOUT_US      10000
#define AIROHA_GPON_PLOAMU_TIMEOUT_US   1000
#define AIROHA_GPON_TO1_MS              10000
/* Consecutive TO1 expiries before the MAC epoch is reset. */
#define AIROHA_GPON_TO1_MAX_RETRIES     20
#define AIROHA_GPON_TO2_MS              100
#define AIROHA_GPON_RESTART_DELAY_MS    500

static inline u32 airoha_gpon_read(struct airoha_xpon *xpon, u32 reg)
{
	return readl(xpon->gpon_base + reg);
}

static inline void airoha_gpon_write(struct airoha_xpon *xpon, u32 reg,
                                     u32 value)
{
	writel(value, xpon->gpon_base + reg);
}

static inline void airoha_gpon_update_bits(struct airoha_xpon *xpon, u32 reg,
                                           u32 mask, u32 value)
{
	u32 old_value = airoha_gpon_read(xpon, reg);

	airoha_gpon_write(xpon, reg, (old_value & ~mask) | (value & mask));
}

bool airoha_xpon_mode_is_gpon(enum airoha_xpon_mode mode)
{
	return mode == AIROHA_XPON_MODE_GPON;
}

bool airoha_xpon_gpon_los(struct airoha_xpon *xpon)
{
	return !!(airoha_pon_phy_read(xpon, AIROHA_GPON_PHY_TRANS_STATUS) &
	          AIROHA_GPON_PHY_TRANS_LOS);
}

bool airoha_xpon_gpon_phy_ready(struct airoha_xpon *xpon)
{
	if (!READ_ONCE(xpon->rx_active) || airoha_xpon_gpon_los(xpon))
		return false;

	return FIELD_GET(AIROHA_GPON_PHY_STA1_STATE,
	                 airoha_pon_phy_read(xpon, AIROHA_GPON_PHY_STA1)) ==
	       AIROHA_GPON_PHY_STA1_READY;
}

u16 airoha_xpon_gpon_omcc_id(struct airoha_xpon *xpon)
{
	return READ_ONCE(xpon->gpon.omcc_valid) ? READ_ONCE(xpon->gpon.omcc_port) :
	                                          U16_MAX;
}

/* ---------------------------------------------------------------------- */
/* Digital PHY                                                             */
/* ---------------------------------------------------------------------- */

static void airoha_xpon_gpon_phy_init(struct airoha_xpon *xpon)
{
	/* GPON framing, board polarity, default delimiter, RX/TX counters. */
	airoha_pon_phy_update_bits(xpon, AIROHA_GPON_PHY_SET10,
	                           AIROHA_GPON_PHY_SET10_GPON,
	                           AIROHA_GPON_PHY_SET10_GPON);
	airoha_pon_phy_write(xpon, AIROHA_GPON_PHY_XPON_SETTING,
	                     xpon->frontend_link.gepon_xpon_setting);
	airoha_pon_phy_write(xpon, AIROHA_GPON_PHY_DELIMITER_GUARD,
	                     AIROHA_GPON_PHY_DELIMITER_DEFAULT);
	airoha_pon_phy_update_bits(xpon, AIROHA_GPON_PHY_RX_CNT_ENABLE,
	                           AIROHA_GPON_PHY_RX_CNT_EN_MASK,
	                           AIROHA_GPON_PHY_RX_CNT_EN_MASK);
	airoha_pon_phy_write(xpon, AIROHA_GPON_PHY_RX_CNT_CTRL, BIT(1));
	airoha_pon_phy_write(xpon, AIROHA_GPON_PHY_RX_CNT_CTRL, BIT(3));
	airoha_pon_phy_write(xpon, AIROHA_GPON_PHY_RX_CNT_CTRL, BIT(5));
	airoha_pon_phy_update_bits(xpon, AIROHA_GPON_PHY_TX_CNT_CTRL,
	                           BIT(2) | AIROHA_GPON_PHY_TX_CNT_ENABLE,
	                           BIT(2) | AIROHA_GPON_PHY_TX_CNT_ENABLE);
	airoha_pon_phy_update_bits(xpon, AIROHA_GPON_PHY_FW_READY,
	                           AIROHA_GPON_PHY_FW_READY_BIT,
	                           AIROHA_GPON_PHY_FW_READY_BIT);
}

static void airoha_xpon_gpon_phy_set_oper(struct airoha_xpon *xpon,
                                          enum airoha_gpon_state state)
{
	u32 mask = AIROHA_GPON_PHY_EXT_OPER, value;

	switch (state) {
	case AIROHA_GPON_O2:
		/* O2 clears the extended lengths, extended mode and state. */
		mask |= AIROHA_GPON_PHY_EXT_O3_O4 | AIROHA_GPON_PHY_EXT_O5 |
		        AIROHA_GPON_PHY_EXT_MODE;
		value = 0;
		break;
	case AIROHA_GPON_O3:
	case AIROHA_GPON_O4:
		value = FIELD_PREP(AIROHA_GPON_PHY_EXT_OPER,
		                   AIROHA_GPON_PHY_OPER_RANGING);
		break;
	case AIROHA_GPON_O5:
		value = FIELD_PREP(AIROHA_GPON_PHY_EXT_OPER,
		                   AIROHA_GPON_PHY_OPER_OPERATION);
		break;
	default:
		return;
	}
	airoha_pon_phy_update_bits(xpon, AIROHA_GPON_PHY_EXT_PREAMBLE, mask,
	                           value);
}

/* Sub-byte EqD: the MAC takes whole bytes, the PHY delays the rest. */
static void airoha_xpon_gpon_phy_set_bit_delay(struct airoha_xpon *xpon,
                                               u32 delay)
{
	airoha_pon_phy_update_bits(
		xpon, AIROHA_GPON_PHY_SET5,
		AIROHA_GPON_PHY_SET5_BIT_DELAY | AIROHA_GPON_PHY_SET5_BIT_DLY_EN,
		FIELD_PREP(AIROHA_GPON_PHY_SET5_BIT_DELAY, delay & 7) |
			AIROHA_GPON_PHY_SET5_BIT_DLY_EN);
}

/* BIP errors: latch, read twice as the vendor does, then clear. */
static u32 airoha_xpon_gpon_take_bip(struct airoha_xpon *xpon)
{
	u32 count;

	airoha_pon_phy_write(xpon, AIROHA_GPON_PHY_RX_CNT_CTRL,
	                     AIROHA_GPON_PHY_RX_BIP_LATCH);
	airoha_pon_phy_read(xpon, AIROHA_GPON_PHY_RX_BIP_COUNTER);
	count = airoha_pon_phy_read(xpon, AIROHA_GPON_PHY_RX_BIP_COUNTER);
	airoha_pon_phy_write(xpon, AIROHA_GPON_PHY_RX_CNT_CTRL,
	                     AIROHA_GPON_PHY_RX_BIP_CLEAR);
	airoha_pon_phy_read(xpon, AIROHA_GPON_PHY_RX_CNT_CTRL);
	return count;
}

/* ---------------------------------------------------------------------- */
/* T-CONT and GEM tables (ploam_lock held)                                 */
/* ---------------------------------------------------------------------- */

static int airoha_xpon_gpon_wait(struct airoha_xpon *xpon, u32 reg, u32 mask)
{
	u32 value;

	return readl_poll_timeout_atomic(xpon->gpon_base + reg, value,
	                                 value & mask, 1,
	                                 AIROHA_GPON_CMD_TIMEOUT_US);
}

int airoha_xpon_gpon_set_tcont(struct airoha_xpon *xpon, u8 index,
                               u16 alloc_id, bool valid)
{
	if (index >= AIROHA_GPON_MAX_TCONT ||
	    (valid && alloc_id > AIROHA_GPON_TCONT_ID_MASK))
		return -EINVAL;

	if (index < 16) {
		u32 reg = AIROHA_GPON_TCONT_ID_0_1 + (index / 2) * 4;
		u32 value = airoha_gpon_read(xpon, reg);

		if (index & 1) {
			value &= ~((AIROHA_GPON_TCONT_ID_MASK
			            << AIROHA_GPON_TCONT1_SHIFT) |
			           AIROHA_GPON_TCONT1_VALID);
			if (valid)
				value |= (alloc_id << AIROHA_GPON_TCONT1_SHIFT) |
				         AIROHA_GPON_TCONT1_VALID;
		} else {
			value &= ~(AIROHA_GPON_TCONT_ID_MASK |
			           AIROHA_GPON_TCONT0_VALID);
			if (valid)
				value |= alloc_id | AIROHA_GPON_TCONT0_VALID;
		}
		airoha_gpon_write(xpon, reg, value);
	} else {
		u32 command = AIROHA_GPON_TCONT16_CMD_EXEC |
		              ((index - 16) << AIROHA_GPON_TCONT16_IDX_SHIFT);

		if (valid)
			command |= AIROHA_GPON_TCONT16_VALID | alloc_id;
		airoha_gpon_write(xpon, AIROHA_GPON_TCONT_ID_16_31_CFG, command);
		if (airoha_xpon_gpon_wait(xpon, AIROHA_GPON_TCONT_ID_16_31_STS,
		                          AIROHA_GPON_TCONT16_CMD_DONE))
			return -ETIMEDOUT;
	}

	xpon->gpon.tcont_alloc[index] = valid ? alloc_id :
	                                        AIROHA_GPON_TCONT_UNASSIGNED;
	return 0;
}

int airoha_xpon_gpon_get_tcont(struct airoha_xpon *xpon, u8 index,
                               u16 *alloc_id, bool *valid)
{
	if (index >= AIROHA_GPON_MAX_TCONT)
		return -EINVAL;

	/* The indirect T-CONT 16..31 port has no read command; use the shadow. */
	*valid = xpon->gpon.tcont_alloc[index] != AIROHA_GPON_TCONT_UNASSIGNED;
	*alloc_id = *valid ? xpon->gpon.tcont_alloc[index] : 0;
	return 0;
}

static void airoha_xpon_gpon_clear_tcont_table(struct airoha_xpon *xpon)
{
	unsigned int i;

	for (i = 0; i < AIROHA_GPON_MAX_TCONT; i++)
		if (airoha_xpon_gpon_set_tcont(xpon, i, 0, false))
			dev_warn_ratelimited(xpon->dev,
			                     "GPON T-CONT %u clear failed\n", i);
}

static int airoha_xpon_gpon_read_gem(struct airoha_xpon *xpon, u16 gem_id,
                                     bool *valid, bool *encrypted)
{
	u32 status;

	airoha_gpon_write(xpon, AIROHA_GPON_GEM_PORT_CFG, gem_id);
	/* Let the engine clear the previous completion before polling. */
	udelay(1);
	if (airoha_xpon_gpon_wait(xpon, AIROHA_GPON_GEM_PORT_STS,
	                          AIROHA_GPON_GEM_CMD_DONE))
		return -ETIMEDOUT;

	status = airoha_gpon_read(xpon, AIROHA_GPON_GEM_PORT_STS);
	*valid = !!(status & AIROHA_GPON_GEM_STS_VALID);
	*encrypted = !!(status & AIROHA_GPON_GEM_STS_ENCRYPT);
	return 0;
}

int airoha_xpon_gpon_set_gem(struct airoha_xpon *xpon, u16 gem_id, bool valid)
{
	bool encrypted, read_valid, read_encrypted;
	u32 command;
	int retry, ret = 0;

	if (gem_id >= AIROHA_GPON_MAX_GEM)
		return -EINVAL;

	/* The OMCC (and GEM 0) is never encrypted in GPON, G.984.3 12.2. */
	encrypted = valid && gem_id && gem_id != airoha_xpon_gpon_omcc_id(xpon) &&
	            test_bit(gem_id, xpon->gpon.encrypted_gems);
	command = AIROHA_GPON_GEM_CMD_WRITE | gem_id;
	if (valid)
		command |= AIROHA_GPON_GEM_VALID;
	if (encrypted)
		command |= AIROHA_GPON_GEM_ENCRYPT;

	for (retry = 0; retry < 3; retry++) {
		airoha_gpon_write(xpon, AIROHA_GPON_GEM_PORT_CFG, command);
		udelay(1);
		ret = airoha_xpon_gpon_wait(xpon, AIROHA_GPON_GEM_PORT_STS,
		                            AIROHA_GPON_GEM_CMD_DONE);
		if (ret)
			continue;
		ret = airoha_xpon_gpon_read_gem(xpon, gem_id, &read_valid,
		                                &read_encrypted);
		if (!ret && read_valid == valid && read_encrypted == encrypted)
			return 0;
		usleep_range(10, 20);
	}

	dev_err(xpon->dev, "GPON GEM %u configuration failed: valid=%u ret=%d\n",
	        gem_id, valid, ret);
	return ret ?: -EIO;
}

/* ---------------------------------------------------------------------- */
/* Upstream gate and OMCI link                                             */
/* ---------------------------------------------------------------------- */

void airoha_xpon_gpon_update_omci_link(struct airoha_xpon *xpon)
{
	bool ready = READ_ONCE(xpon->onu_state) == AIROHA_GPON_O5 &&
	             READ_ONCE(xpon->gpon.omcc_valid) &&
	             READ_ONCE(xpon->tx_armed);

	/* GPON has no OMCI integrity key; the MAC appends the CRC trailer. */
	airoha_xpon_omci_set_link(xpon->omci, ready,
	                          ready ? xpon->gpon.omcc_port :
	                                  AIROHA_XGPON_BROADCAST_ID,
	                          0);
}

void airoha_xpon_gpon_disarm_upstream(struct airoha_xpon *xpon)
{
	int ret;

	WRITE_ONCE(xpon->tx_armed, false);
	airoha_xpon_gpon_update_omci_link(xpon);
	ret = airoha_pon_frontend_set_tx_enable(xpon->frontend, false);
	if (ret)
		dev_warn_ratelimited(xpon->dev,
		                     "failed to close GPON optical TX gate: %d\n",
		                     ret);
}

static void airoha_xpon_gpon_arm_upstream(struct airoha_xpon *xpon)
{
	int ret;

	if (READ_ONCE(xpon->stopping) ||
	    !xpon->identity.active_identity.serial_configured)
		return;

	/*
	 * AN7581 keeps the frontend TX path closed in O2 and opens it from
	 * Upstream_Overhead immediately before O3. BEN still gates each burst
	 * to an OLT grant.
	 */
	ret = airoha_pon_frontend_set_tx_enable(xpon->frontend, true);
	if (ret) {
		dev_warn(xpon->dev,
		         "failed to open the GPON optical TX gate for O3: %d\n",
		         ret);
		return;
	}
	WRITE_ONCE(xpon->tx_armed, true);
	airoha_xpon_gpon_update_omci_link(xpon);
}

void airoha_xpon_gpon_clear_assignment(struct airoha_xpon *xpon)
{
	airoha_gpon_write(xpon, AIROHA_GPON_ONU_ID,
	                  AIROHA_GPON_PLOAM_ONU_UNASSIGNED);
	airoha_gpon_write(xpon, AIROHA_GPON_OMCI_ID, 0);
	WRITE_ONCE(xpon->gpon.omcc_valid, false);
	bitmap_zero(xpon->gpon.encrypted_gems, AIROHA_GPON_MAX_GEM);
}

static void airoha_xpon_gpon_request_restart(struct airoha_xpon *xpon)
{
	/* link_work performs the MAC epoch reset under state_lock. */
	atomic_set(&xpon->mac_restart_pending, 1);
	mod_delayed_work(system_wq, &xpon->link_work, 0);
}

/* ---------------------------------------------------------------------- */
/* PLOAM callbacks (gpon.lock held)                                        */
/* ---------------------------------------------------------------------- */

static void airoha_xpon_gpon_send_upstream(void *priv,
                                           const struct airoha_gpon_ploam_msg *msg,
                                           int times)
{
	struct airoha_xpon *xpon = priv;
	u8 type = (msg->value[0] >> 16) & 0xff;
	int t;

	if (type != AIROHA_GPON_PLOAMU_DYING_GASP &&
	    !airoha_xpon_gpon_phy_ready(xpon)) {
		xpon->gpon.ploamu_dropped++;
		return;
	}

	for (t = 0; t < times; t++) {
		u32 status;

		if (readl_poll_timeout_atomic(
			    xpon->gpon_base + AIROHA_GPON_PLOAMU_FIFO_STS, status,
			    FIELD_GET(AIROHA_GPON_FIFO_COUNT, status) >=
				    AIROHA_GPON_PLOAM_WORDS,
			    1, AIROHA_GPON_PLOAMU_TIMEOUT_US)) {
			xpon->gpon.ploamu_dropped++;
			dev_warn_ratelimited(xpon->dev,
			                     "GPON PLOAMu FIFO full: type=0x%02x copy=%d/%d\n",
			                     type, t + 1, times);
			return;
		}
		airoha_gpon_write(xpon, AIROHA_GPON_PLOAMU_WDATA, msg->value[0]);
		airoha_gpon_write(xpon, AIROHA_GPON_PLOAMU_WDATA, msg->value[1]);
		airoha_gpon_write(xpon, AIROHA_GPON_PLOAMU_WDATA, msg->value[2]);
		xpon->stats.mib_total[AIROHA_XPON_MIB_PLOAMU_TX]++;
	}
	if (type == AIROHA_GPON_PLOAMU_REI)
		xpon->gpon.rei_sent++;
}

static void airoha_xpon_gpon_set_onu_id(void *priv, u8 onu_id)
{
	struct airoha_xpon *xpon = priv;

	dev_info(xpon->dev, "GPON assigned ONU-ID %u\n", onu_id);
	airoha_gpon_write(xpon, AIROHA_GPON_ONU_ID,
	                  AIROHA_GPON_ONU_ID_VALID | onu_id);
	WRITE_ONCE(xpon->onu_id, onu_id);
}

static void airoha_xpon_gpon_set_eqd_o4(void *priv, u32 byte_delay,
                                        u32 bit_delay)
{
	struct airoha_xpon *xpon = priv;

	dev_info(xpon->dev, "GPON O4 EqD: byte_delay=%u bit_delay=%u\n",
	         byte_delay, bit_delay);
	xpon->gpon.byte_delay = byte_delay;
	xpon->gpon.bit_delay = bit_delay;
	airoha_gpon_write(xpon, AIROHA_GPON_EQD, byte_delay);
	airoha_xpon_gpon_phy_set_bit_delay(xpon, bit_delay);
	WRITE_ONCE(xpon->eqd, byte_delay | bit_delay);
}

/*
 * O5 EqD changes follow the vendor modify_eqd(): the MAC internal byte delay
 * (DBG_TX_SYNC_OFFSET[1:0]) decides how far the byte part can move.
 */
static void airoha_xpon_gpon_adjust_eqd_o5(void *priv, u32 new_eqd)
{
	struct airoha_xpon *xpon = priv;
	u32 curr_eqd = airoha_gpon_ploam_eqd(xpon->gpon.ploam);
	int delta = (int)new_eqd - (int)curr_eqd;
	int internal, k, a, b, adjust;

	if (!delta)
		return;

	internal = airoha_gpon_read(xpon, AIROHA_GPON_DBG_TX_SYNC_OFFSET) &
	           AIROHA_GPON_TX_SYNC_OFFSET_MASK;
	if (delta > 0) {
		k = delta + (int)xpon->gpon.bit_delay;
		a = k >> 3;
		b = k & 7;
		adjust = ((internal + (a & 3)) <= 3 ? 0 : 8) + (a - (a & 3)) -
		         (a & 3);
		xpon->gpon.byte_delay += (u32)(adjust << 3);
	} else {
		k = -delta - (int)xpon->gpon.bit_delay;
		a = k > 0 ? (k >> 3) + !!(k & 7) : 0;
		b = (a << 3) - k;
		adjust = (internal >= (a & 3) ? 0 : 8) + (a - (a & 3)) - (a & 3);
		xpon->gpon.byte_delay -= (u32)(adjust << 3);
	}
	xpon->gpon.bit_delay = (u32)b;
	airoha_gpon_write(xpon, AIROHA_GPON_EQD, xpon->gpon.byte_delay);
	airoha_xpon_gpon_phy_set_bit_delay(xpon, xpon->gpon.bit_delay);
	WRITE_ONCE(xpon->eqd, new_eqd);
	dev_info(xpon->dev,
	         "GPON O5 EqD %u -> %u: byte_delay=%u bit_delay=%u\n", curr_eqd,
	         new_eqd, xpon->gpon.byte_delay, xpon->gpon.bit_delay);
}

static void airoha_xpon_gpon_enable_us_fec(void *priv)
{
	struct airoha_xpon *xpon = priv;

	airoha_gpon_update_bits(xpon, AIROHA_GPON_GBL_CFG,
	                        AIROHA_GPON_GBL_US_FEC_EN,
	                        AIROHA_GPON_GBL_US_FEC_EN);
}

static void airoha_xpon_gpon_set_overhead(void *priv, u8 guard_bits,
                                          u8 t1_pbits, u8 t2_pbits,
                                          u8 t3_pbits, const u8 delim[3],
                                          bool delay_mode, u16 delay_time)
{
	struct airoha_xpon *xpon = priv;
	u8 guard = guard_bits ?: AIROHA_GPON_GUARD_BITS_DEFAULT;

	dev_info(xpon->dev,
	         "GPON Upstream_Overhead: guard=%u t1=%u t2=%u t3=%u delimiter=%02x%02x%02x pre-delay=%u/%u\n",
	         guard_bits, t1_pbits, t2_pbits, t3_pbits, delim[0], delim[1],
	         delim[2], delay_mode, delay_time);

	/* The PHY swaps the T1 and T2 fields relative to the PLOAM layout. */
	airoha_pon_phy_write(xpon, AIROHA_GPON_PHY_PREAMBLE,
	                     FIELD_PREP(AIROHA_GPON_PHY_PRE_GUARD, guard) |
	                             FIELD_PREP(AIROHA_GPON_PHY_PRE_T1, t2_pbits) |
	                             FIELD_PREP(AIROHA_GPON_PHY_PRE_T2, t1_pbits) |
	                             FIELD_PREP(AIROHA_GPON_PHY_PRE_T3, t3_pbits));
	airoha_pon_phy_write(xpon, AIROHA_GPON_PHY_DELIMITER_GUARD,
	                     (u32)AIROHA_GPON_PHY_TX_EN_PATTERN << 24 |
	                             (u32)delim[0] << 16 | (u32)delim[1] << 8 |
	                             delim[2]);
	airoha_gpon_write(xpon, AIROHA_GPON_PLOU_GUARD_BIT, guard);
	airoha_gpon_write(xpon, AIROHA_GPON_PLOU_PRMBL_TYPE1_2,
	                  (u32)t1_pbits << 16 | t2_pbits);
	airoha_gpon_write(xpon, AIROHA_GPON_PRE_ASSIGNED_DLY,
	                  (delay_mode ? AIROHA_GPON_PRE_DLY_EN : 0) |
	                          (delay_time & AIROHA_GPON_PRE_DLY_MASK));
	airoha_xpon_gpon_arm_upstream(xpon);
}

static void airoha_xpon_gpon_set_t3_preamble(void *priv, u8 o3_t3, u8 o5_t3)
{
	struct airoha_xpon *xpon = priv;

	/* G_PLOu_PRMBL_TYPE3: bit 24 ebl_en, [15:8] O5 T3, [7:0] O3/O4 T3. */
	airoha_gpon_write(xpon, AIROHA_GPON_PLOU_PRMBL_TYPE3,
	                  BIT(24) | (u32)o5_t3 << 8 | o3_t3);
	airoha_pon_phy_update_bits(
		xpon, AIROHA_GPON_PHY_EXT_PREAMBLE,
		AIROHA_GPON_PHY_EXT_O3_O4 | AIROHA_GPON_PHY_EXT_O5 |
			AIROHA_GPON_PHY_EXT_MODE | AIROHA_GPON_PHY_EXT_OPER,
		FIELD_PREP(AIROHA_GPON_PHY_EXT_O3_O4, o3_t3) |
			FIELD_PREP(AIROHA_GPON_PHY_EXT_O5, o5_t3) |
			AIROHA_GPON_PHY_EXT_MODE |
			FIELD_PREP(AIROHA_GPON_PHY_EXT_OPER,
		                   AIROHA_GPON_PHY_OPER_RANGING));
}

static void airoha_xpon_gpon_set_key_switch_time(void *priv, u32 superframe)
{
	struct airoha_xpon *xpon = priv;

	airoha_gpon_write(xpon, AIROHA_GPON_AES_CFG,
	                  superframe & AIROHA_GPON_AES_SWITCH_MASK);
}

/* Shadow key words are least significant first: word 0 takes key[12..15]. */
static void airoha_xpon_gpon_load_aes_shadow(struct airoha_xpon *xpon,
                                             const u8 key[16])
{
	unsigned int i;

	for (i = 0; i < 4; i++)
		airoha_gpon_write(xpon, AIROHA_GPON_AES_SHADOW_KEY0 + i * 4,
		                  get_unaligned_be32(key + (3 - i) * 4));
	airoha_gpon_write(xpon, AIROHA_GPON_AES_CFG, 0);
}

static void airoha_xpon_gpon_request_new_key(void *priv, u8 key[16])
{
	struct airoha_xpon *xpon = priv;

	get_random_bytes(key, 16);
	airoha_xpon_gpon_load_aes_shadow(xpon, key);
	dev_info(xpon->dev, "GPON generated a new downstream AES key\n");
}

static void airoha_xpon_gpon_set_ber_interval(void *priv, u32 interval_ms)
{
	struct airoha_xpon *xpon = priv;

	xpon->gpon.ber_interval_ms = interval_ms;
	if (interval_ms && READ_ONCE(xpon->onu_state) == AIROHA_GPON_O5)
		mod_delayed_work(system_wq, &xpon->gpon.ber_work,
		                 msecs_to_jiffies(interval_ms));
	else
		cancel_delayed_work(&xpon->gpon.ber_work);
}

static int airoha_xpon_gpon_set_omci_gem(void *priv, u16 port_id, bool valid)
{
	struct airoha_xpon *xpon = priv;
	u8 onu_id = airoha_gpon_ploam_onu_id(xpon->gpon.ploam);
	u32 value;
	int ret;

	mutex_lock(&xpon->ploam_lock);
	if (!valid) {
		WRITE_ONCE(xpon->gpon.omcc_valid, false);
		airoha_gpon_write(xpon, AIROHA_GPON_OMCI_ID, 0);
		airoha_xpon_gpon_set_gem(xpon, port_id, false);
		ret = airoha_xpon_gpon_set_tcont(xpon, 0, 0, false);
		goto out;
	}

	/* T-CONT 0 carries the OMCC on the default Alloc-ID (the ONU-ID). */
	ret = airoha_xpon_gpon_set_tcont(xpon, 0, onu_id, true);
	if (ret)
		goto out;
	WRITE_ONCE(xpon->gpon.omcc_port, port_id);
	WRITE_ONCE(xpon->gpon.omcc_valid, true);
	ret = airoha_xpon_gpon_set_gem(xpon, port_id, true);
	if (ret)
		goto err_tcont;

	value = AIROHA_GPON_OMCI_PORT_VALID | (port_id & AIROHA_GPON_OMCI_PORT_MASK);
	airoha_gpon_write(xpon, AIROHA_GPON_OMCI_ID, value);
	if ((airoha_gpon_read(xpon, AIROHA_GPON_OMCI_ID) &
	     (AIROHA_GPON_OMCI_PORT_VALID | AIROHA_GPON_OMCI_PORT_MASK)) != value) {
		ret = -EIO;
		airoha_xpon_gpon_set_gem(xpon, port_id, false);
		goto err_tcont;
	}
	dev_info(xpon->dev, "GPON OMCC on GEM %u, T-CONT 0 Alloc-ID %u\n",
	         port_id, onu_id);
	goto out;

err_tcont:
	WRITE_ONCE(xpon->gpon.omcc_valid, false);
	airoha_xpon_gpon_set_tcont(xpon, 0, 0, false);
	dev_err(xpon->dev, "GPON OMCC GEM %u setup failed: %d\n", port_id, ret);
out:
	mutex_unlock(&xpon->ploam_lock);
	airoha_xpon_gpon_update_omci_link(xpon);
	return ret;
}

static void airoha_xpon_gpon_set_gem_encryption(void *priv, u16 port_id,
                                                u8 encrypt_mode)
{
	struct airoha_xpon *xpon = priv;
	bool valid = false;
	unsigned int i;

	if (port_id >= AIROHA_GPON_MAX_GEM)
		return;
	/* Some OLTs also announce encryption for GEM 0; the OMCC stays clear. */
	if (port_id && encrypt_mode == 3)
		set_bit(port_id, xpon->gpon.encrypted_gems);
	else
		clear_bit(port_id, xpon->gpon.encrypted_gems);

	/* Reprogram an installed GEM; data paths installed later read the bitmap. */
	mutex_lock(&xpon->ploam_lock);
	for (i = 0; i < xpon->data_path.count; i++)
		if (xpon->data_path.entries[i].gem_id == port_id)
			valid = true;
	if (valid && airoha_xpon_gpon_set_gem(xpon, port_id, true))
		dev_err(xpon->dev, "GPON GEM %u encryption update failed\n",
		        port_id);
	mutex_unlock(&xpon->ploam_lock);
	dev_info(xpon->dev, "GPON GEM %u encryption mode %u\n", port_id,
	         encrypt_mode);
}

static void airoha_xpon_gpon_set_alloc_id(void *priv, u16 alloc_id,
                                          bool allocate)
{
	struct airoha_xpon *xpon = priv;
	int free_index = -1, index = -1, ret = 0;
	unsigned int i;

	if (alloc_id > AIROHA_GPON_TCONT_ID_MASK)
		return;

	mutex_lock(&xpon->ploam_lock);
	for (i = 1; i < AIROHA_GPON_MAX_TCONT; i++) {
		if (xpon->gpon.tcont_alloc[i] == alloc_id)
			index = i;
		else if (free_index < 0 &&
		         xpon->gpon.tcont_alloc[i] == AIROHA_GPON_TCONT_UNASSIGNED)
			free_index = i;
	}
	if (allocate && index < 0) {
		ret = free_index < 0 ? -ENOSPC :
		                       airoha_xpon_gpon_set_tcont(xpon, free_index,
		                                                  alloc_id, true);
	} else if (!allocate && index >= 0) {
		ret = airoha_xpon_gpon_set_tcont(xpon, index, 0, false);
	}
	mutex_unlock(&xpon->ploam_lock);

	dev_info(xpon->dev, "GPON Alloc-ID %u %s%s\n", alloc_id,
	         allocate ? "assigned" : "released", ret ? " (failed)" : "");
	if (!ret && allocate) {
		/* OMCI data paths may be waiting for this Alloc-ID. */
		atomic_set(&xpon->data_path_retry_pending, 1);
		mod_delayed_work(system_wq, &xpon->link_work, 0);
	}
}

static void airoha_xpon_gpon_state_changed(void *priv,
                                           enum airoha_gpon_state state)
{
	struct airoha_xpon *xpon = priv;

	airoha_xpon_gpon_phy_set_oper(xpon, state);
	airoha_gpon_write(xpon, AIROHA_GPON_ACTIVATION_ST, state & 7);
	WRITE_ONCE(xpon->onu_state, (enum airoha_xgpon_onu_state)state);
	dev_info(xpon->dev, "GPON state -> O%u\n", state);

	if (state != AIROHA_GPON_O5)
		cancel_delayed_work(&xpon->gpon.ber_work);

	switch (state) {
	case AIROHA_GPON_O2:
		airoha_xpon_gpon_disarm_upstream(xpon);
		airoha_gpon_write(xpon, AIROHA_GPON_RSP_TIME,
		                  AIROHA_GPON_RSP_TIME_ACTIVATION);
		/* A stale bit delay would offset the next serial-number burst. */
		xpon->gpon.byte_delay = 0;
		xpon->gpon.bit_delay = 0;
		airoha_xpon_gpon_phy_set_bit_delay(xpon, 0);
		fallthrough;
	case AIROHA_GPON_O3:
	case AIROHA_GPON_O4:
		mod_delayed_work(system_wq, &xpon->gpon.to1_work,
		                 msecs_to_jiffies(AIROHA_GPON_TO1_MS));
		break;
	case AIROHA_GPON_O5:
		airoha_gpon_update_bits(xpon, AIROHA_GPON_MBI_MPI_STOP,
		                        AIROHA_GPON_DEL_RX_STOP, 0);
		cancel_delayed_work(&xpon->gpon.to1_work);
		xpon->gpon.to1_failures = 0;
		if (xpon->gpon.ber_interval_ms)
			mod_delayed_work(system_wq, &xpon->gpon.ber_work,
			                 msecs_to_jiffies(xpon->gpon.ber_interval_ms));
		dev_info(xpon->dev, "GPON O5: operational, ONU-ID=%u\n",
		         airoha_gpon_ploam_onu_id(xpon->gpon.ploam));
		break;
	case AIROHA_GPON_O6:
		cancel_delayed_work(&xpon->gpon.to1_work);
		mod_delayed_work(system_wq, &xpon->gpon.to2_work,
		                 msecs_to_jiffies(AIROHA_GPON_TO2_MS));
		break;
	case AIROHA_GPON_O7:
		/* An ONU in emergency stop must not transmit, G.984.3. */
		cancel_delayed_work(&xpon->gpon.to1_work);
		cancel_delayed_work(&xpon->gpon.to2_work);
		airoha_xpon_gpon_disarm_upstream(xpon);
		airoha_gpon_write(xpon, AIROHA_GPON_ONU_ID,
		                  AIROHA_GPON_PLOAM_ONU_UNASSIGNED);
		break;
	case AIROHA_GPON_O1:
		cancel_delayed_work(&xpon->gpon.to1_work);
		cancel_delayed_work(&xpon->gpon.to2_work);
		break;
	}

	airoha_xpon_gpon_update_omci_link(xpon);
	airoha_xpon_leds_update(xpon);
}

static void airoha_xpon_gpon_deactivate(void *priv)
{
	struct airoha_xpon *xpon = priv;

	xpon->gpon.deactivations++;
	dev_info(xpon->dev, "GPON Deactivate_ONU-ID from the OLT\n");
	airoha_xpon_gpon_request_restart(xpon);
}

static const struct airoha_gpon_ploam_ops airoha_xpon_gpon_ploam_ops = {
	.send_upstream = airoha_xpon_gpon_send_upstream,
	.set_onu_id = airoha_xpon_gpon_set_onu_id,
	.set_eqd_o4 = airoha_xpon_gpon_set_eqd_o4,
	.adjust_eqd_o5 = airoha_xpon_gpon_adjust_eqd_o5,
	.enable_us_fec = airoha_xpon_gpon_enable_us_fec,
	.set_overhead = airoha_xpon_gpon_set_overhead,
	.set_t3_preamble = airoha_xpon_gpon_set_t3_preamble,
	.set_key_switch_time = airoha_xpon_gpon_set_key_switch_time,
	.request_new_key = airoha_xpon_gpon_request_new_key,
	.set_ber_interval = airoha_xpon_gpon_set_ber_interval,
	.set_omci_gem = airoha_xpon_gpon_set_omci_gem,
	.set_gem_encryption = airoha_xpon_gpon_set_gem_encryption,
	.set_alloc_id = airoha_xpon_gpon_set_alloc_id,
	.state_changed = airoha_xpon_gpon_state_changed,
	.deactivate = airoha_xpon_gpon_deactivate,
};

/* ---------------------------------------------------------------------- */
/* Timers                                                                  */
/* ---------------------------------------------------------------------- */

/* TO1: no Ranging_Time within 10 s of O3/O4 returns to O2. */
static void airoha_xpon_gpon_to1_work(struct work_struct *work)
{
	struct airoha_xpon *xpon = container_of(to_delayed_work(work),
	                                        struct airoha_xpon,
	                                        gpon.to1_work);
	enum airoha_gpon_state state;

	mutex_lock(&xpon->gpon.lock);
	state = airoha_gpon_ploam_state(xpon->gpon.ploam);
	if (state != AIROHA_GPON_O3 && state != AIROHA_GPON_O4)
		goto out;

	xpon->gpon.to1_expired++;
	/* A missed ranging cycle is cheap; only a long run means a stuck MAC. */
	if (++xpon->gpon.to1_failures < AIROHA_GPON_TO1_MAX_RETRIES) {
		dev_warn(xpon->dev, "GPON TO1 expired in O%u (%u/%u), returning to O2\n",
		         state, xpon->gpon.to1_failures,
		         AIROHA_GPON_TO1_MAX_RETRIES);
		airoha_gpon_write(xpon, AIROHA_GPON_ONU_ID,
		                  AIROHA_GPON_PLOAM_ONU_UNASSIGNED);
		airoha_gpon_ploam_reset(xpon->gpon.ploam);
		airoha_gpon_ploam_start(xpon->gpon.ploam);
	} else {
		dev_err(xpon->dev,
		        "GPON TO1 expired %u times without O5; resetting the MAC\n",
		        xpon->gpon.to1_failures);
		xpon->gpon.to1_failures = 0;
		airoha_xpon_gpon_request_restart(xpon);
	}
out:
	mutex_unlock(&xpon->gpon.lock);
}

/* TO2: no Popup within 100 ms of O6 resets the line. */
static void airoha_xpon_gpon_to2_work(struct work_struct *work)
{
	struct airoha_xpon *xpon = container_of(to_delayed_work(work),
	                                        struct airoha_xpon,
	                                        gpon.to2_work);

	mutex_lock(&xpon->gpon.lock);
	if (airoha_gpon_ploam_state(xpon->gpon.ploam) == AIROHA_GPON_O6) {
		xpon->gpon.to2_expired++;
		dev_warn(xpon->dev, "GPON TO2 expired in O6, resetting\n");
		airoha_xpon_gpon_request_restart(xpon);
	}
	mutex_unlock(&xpon->gpon.lock);
}

static void airoha_xpon_gpon_ber_work(struct work_struct *work)
{
	struct airoha_xpon *xpon = container_of(to_delayed_work(work),
	                                        struct airoha_xpon,
	                                        gpon.ber_work);
	u32 count;

	mutex_lock(&xpon->gpon.lock);
	if (!xpon->gpon.ber_interval_ms ||
	    airoha_gpon_ploam_state(xpon->gpon.ploam) != AIROHA_GPON_O5 ||
	    !airoha_xpon_gpon_phy_ready(xpon))
		goto out;

	count = airoha_xpon_gpon_take_bip(xpon);
	xpon->gpon.bip_total += count;
	airoha_gpon_ploam_notify_ber(xpon->gpon.ploam, count);
	mod_delayed_work(system_wq, &xpon->gpon.ber_work,
	                 msecs_to_jiffies(xpon->gpon.ber_interval_ms));
out:
	mutex_unlock(&xpon->gpon.lock);
}

/* ---------------------------------------------------------------------- */
/* Interrupts                                                              */
/* ---------------------------------------------------------------------- */

static void airoha_xpon_gpon_fastpath_assign(struct airoha_xpon *xpon,
                                             const struct airoha_gpon_ploam_msg *msg)
{
	const u8 *sn = xpon->identity.active_identity.serial_number;
	u8 body[AIROHA_GPON_PLOAM_WORDS * 4];
	unsigned int i;

	if ((msg->value[0] >> 24) != AIROHA_GPON_PLOAM_ONU_BCAST ||
	    ((msg->value[0] >> 16) & 0xff) != AIROHA_GPON_PLOAMD_ASSIGN_ONU_ID)
		return;
	if ((airoha_gpon_read(xpon, AIROHA_GPON_ACTIVATION_ST) & 7) !=
	    AIROHA_GPON_O3)
		return;
	for (i = 0; i < AIROHA_GPON_PLOAM_WORDS; i++)
		put_unaligned_be32(msg->value[i], body + i * 4);
	if (memcmp(body + 3, sn, 8))
		return;

	/*
	 * The OLT may grant the first ranging slot right after Assign_ONU-ID,
	 * so O4 and the ONU-ID are visible before the IRQ thread runs.
	 */
	airoha_gpon_write(xpon, AIROHA_GPON_ACTIVATION_ST, AIROHA_GPON_O4);
	wmb();
	airoha_gpon_write(xpon, AIROHA_GPON_ONU_ID,
	                  AIROHA_GPON_ONU_ID_VALID | body[2]);
	xpon->gpon.assign_onu_fastpath++;
}

irqreturn_t airoha_xpon_gpon_irq_fast(struct airoha_xpon *xpon)
{
	u32 status, events;
	int budget = AIROHA_GPON_RX_QUEUE_LEN - 1;

	status = airoha_gpon_read(xpon, AIROHA_GPON_INT_STATUS);
	if (!status)
		return IRQ_NONE;
	/* G_INT_STATUS is W1C; acknowledge the complete snapshot. */
	airoha_gpon_write(xpon, AIROHA_GPON_INT_STATUS, status);
	events = status & airoha_gpon_read(xpon, AIROHA_GPON_INT_ENABLE);
	if (!events || READ_ONCE(xpon->stopping))
		return IRQ_HANDLED;

	while ((events & AIROHA_GPON_INT_PLOAMD_RECV) && budget--) {
		struct airoha_gpon_ploam_msg msg;
		u16 head = xpon->gpon.rx_head;
		u16 next = (head + 1) % AIROHA_GPON_RX_QUEUE_LEN;

		if (FIELD_GET(AIROHA_GPON_FIFO_COUNT,
		              airoha_gpon_read(xpon, AIROHA_GPON_PLOAMD_FIFO_STS)) <
		    AIROHA_GPON_PLOAM_WORDS)
			break;
		msg.value[0] = airoha_gpon_read(xpon, AIROHA_GPON_PLOAMD_RDATA);
		msg.value[1] = airoha_gpon_read(xpon, AIROHA_GPON_PLOAMD_RDATA);
		msg.value[2] = airoha_gpon_read(xpon, AIROHA_GPON_PLOAMD_RDATA);
		airoha_xpon_gpon_fastpath_assign(xpon, &msg);
		/* Pairs with the release when the IRQ thread advances the tail. */
		if (next == smp_load_acquire(&xpon->gpon.rx_tail)) {
			xpon->gpon.rx_drops++;
			continue;
		}
		xpon->gpon.rx_queue[head] = msg;
		smp_store_release(&xpon->gpon.rx_head, next);
	}

	atomic_or(events, &xpon->gpon.pending_irqs);
	return IRQ_WAKE_THREAD;
}

irqreturn_t airoha_xpon_gpon_irq(struct airoha_xpon *xpon)
{
	u32 events = atomic_xchg(&xpon->gpon.pending_irqs, 0);
	struct airoha_gpon_ploam_msg msg;
	u16 tail;

	if (events & AIROHA_GPON_INT_SN_REQ_RECV)
		xpon->stats.sn_request_count++;
	if (events & (AIROHA_GPON_INT_SN_SEND_O3 | AIROHA_GPON_INT_SN_SEND_O4))
		xpon->stats.sn_sent_count++;
	if (events & AIROHA_GPON_INT_RANGING_REQ)
		xpon->stats.ranging_request_count++;
	if (events & AIROHA_GPON_INT_TX_LATE_START)
		xpon->stats.tx_late_error_count++;

	mutex_lock(&xpon->gpon.lock);
	for (;;) {
		tail = xpon->gpon.rx_tail;
		/* Pairs with the hard IRQ release after storing a message. */
		if (tail == smp_load_acquire(&xpon->gpon.rx_head))
			break;
		msg = xpon->gpon.rx_queue[tail];
		smp_store_release(&xpon->gpon.rx_tail,
		                  (tail + 1) % AIROHA_GPON_RX_QUEUE_LEN);
		xpon->stats.mib_total[AIROHA_XPON_MIB_PLOAMD_RX]++;
		if (READ_ONCE(xpon->mac_initialized) && !READ_ONCE(xpon->stopping))
			airoha_gpon_ploam_receive(xpon->gpon.ploam, &msg);
	}
	mutex_unlock(&xpon->gpon.lock);

	if (atomic_read(&xpon->mac_restart_pending) ||
	    atomic_read(&xpon->data_path_retry_pending))
		mod_delayed_work(system_wq, &xpon->link_work, 0);
	return IRQ_HANDLED;
}

void airoha_xpon_gpon_mask_irqs(struct airoha_xpon *xpon)
{
	airoha_gpon_write(xpon, AIROHA_GPON_INT_ENABLE, 0);
}

/* ---------------------------------------------------------------------- */
/* Line lifecycle (state_lock held)                                        */
/* ---------------------------------------------------------------------- */

static void airoha_xpon_gpon_reset_activation(struct airoha_xpon *xpon)
{
	airoha_gpon_update_bits(xpon, AIROHA_GPON_GBL_CFG,
	                        AIROHA_GPON_GBL_US_FEC_EN, 0);
	airoha_gpon_write(xpon, AIROHA_GPON_ONU_ID,
	                  AIROHA_GPON_PLOAM_ONU_UNASSIGNED);
	airoha_gpon_write(xpon, AIROHA_GPON_ACTIVATION_ST, AIROHA_GPON_O1);
	airoha_gpon_write(xpon, AIROHA_GPON_PRE_ASSIGNED_DLY, 0);
	airoha_gpon_write(xpon, AIROHA_GPON_EQD, 0);
	airoha_gpon_write(xpon, AIROHA_GPON_RSP_TIME, AIROHA_GPON_RSP_TIME_RESET);
	/* Restore the serial-request threshold and clear the random delay. */
	airoha_gpon_update_bits(xpon, AIROHA_GPON_SN_MSG_CFG,
	                        AIROHA_GPON_SN_REQ_THR_MASK |
	                                AIROHA_GPON_SN_RANDOM_DLY_MASK,
	                        FIELD_PREP(AIROHA_GPON_SN_REQ_THR_MASK,
	                                   AIROHA_GPON_SN_REQ_THRESHOLD));
	xpon->gpon.byte_delay = 0;
	xpon->gpon.bit_delay = 0;
}

static int airoha_xpon_gpon_prepare_mac(struct airoha_xpon *xpon)
{
	u32 stop;

	/*
	 * AN7581 starts every GPON session from a MAC reset with the MBI held
	 * stopped; the table engines need about 1 ms to leave reset.
	 */
	airoha_gpon_update_bits(xpon, AIROHA_GPON_MBI_MPI_STOP,
	                        AIROHA_GPON_MBI_RX_STOP | AIROHA_GPON_MBI_TX_STOP,
	                        AIROHA_GPON_MBI_RX_STOP | AIROHA_GPON_MBI_TX_STOP);
	regmap_set_bits(xpon->scu, AIROHA_GPON_SCU_RSTCTRL1,
	                AIROHA_GPON_SCU_MAC_RESET);
	udelay(1);
	regmap_clear_bits(xpon->scu, AIROHA_GPON_SCU_RSTCTRL1,
	                  AIROHA_GPON_SCU_MAC_RESET);
	usleep_range(1000, 2000);
	airoha_gpon_write(xpon, AIROHA_GPON_INT_ENABLE, 0);

	/*
	 * gponDevMbiStop(XPON_DISABLE): release the GPON/PSE MBI, then wait
	 * before the GEM command engine is used.
	 */
	airoha_gpon_update_bits(xpon, AIROHA_GPON_MBI_MPI_STOP,
	                        AIROHA_GPON_MBI_RX_STOP | AIROHA_GPON_MBI_TX_STOP,
	                        0);
	mdelay(1);

	airoha_gpon_write(xpon, AIROHA_GPON_DBG_GRP_0, U32_MAX);
	airoha_gpon_write(xpon, AIROHA_GPON_DBG_GRP_1, U32_MAX);
	airoha_gpon_update_bits(xpon, AIROHA_GPON_DBG_DLY,
	                        AIROHA_GPON_DBG_DLY_FINE_INT,
	                        FIELD_PREP(AIROHA_GPON_DBG_DLY_FINE_INT,
	                                   AIROHA_GPON_DBG_DLY_FINE_DEFAULT));
	airoha_gpon_update_bits(xpon, AIROHA_GPON_DBG_IDLE_GEM_THLD,
	                        GENMASK(15, 0), AIROHA_GPON_IDLE_GEM_THRESHOLD);
	airoha_gpon_update_bits(xpon, AIROHA_GPON_GBL_CFG,
	                        AIROHA_GPON_GBL_SR_BLK_SIZE,
	                        AIROHA_GPON_DBRU_BLOCK_48B);
	airoha_gpon_update_bits(xpon, AIROHA_GPON_DBG_BWM_FILTER_CTRL,
	                        AIROHA_GPON_BWM_LEN_VALID_CHECK, 0);

	stop = airoha_gpon_read(xpon, AIROHA_GPON_MBI_MPI_STOP);
	if (stop & (AIROHA_GPON_MBI_RX_STOP | AIROHA_GPON_MBI_TX_STOP)) {
		dev_err(xpon->dev, "failed to start the GPON MBI: 0x%08x\n", stop);
		return -EIO;
	}
	return 0;
}

static void airoha_xpon_gpon_counters_start(struct airoha_xpon *xpon)
{
	xpon->stats.mib_last[AIROHA_XPON_MIB_XGTC_RX] =
		airoha_gpon_read(xpon, AIROHA_GPON_DBG_RX_GTC_CNT);
	xpon->stats.mib_last[AIROHA_XPON_MIB_BURSTS_TX] =
		airoha_gpon_read(xpon, AIROHA_GPON_DBG_TX_BST_CNT);
	xpon->stats.mib_last[AIROHA_XPON_MIB_XGEM_RX] =
		airoha_gpon_read(xpon, AIROHA_GPON_DBG_RX_GEM_CNT);
	xpon->stats.mib_last[AIROHA_XPON_MIB_XGEM_TX] =
		airoha_gpon_read(xpon, AIROHA_GPON_DBG_TX_GEM_CNT);
}

void airoha_xpon_gpon_counters_update(struct airoha_xpon *xpon)
{
	static const struct {
		unsigned int index;
		u32 reg;
	} counters[] = {
		{ AIROHA_XPON_MIB_XGTC_RX, AIROHA_GPON_DBG_RX_GTC_CNT },
		{ AIROHA_XPON_MIB_BURSTS_TX, AIROHA_GPON_DBG_TX_BST_CNT },
		{ AIROHA_XPON_MIB_XGEM_RX, AIROHA_GPON_DBG_RX_GEM_CNT },
		{ AIROHA_XPON_MIB_XGEM_TX, AIROHA_GPON_DBG_TX_GEM_CNT },
	};
	unsigned int i;

	lockdep_assert_held(&xpon->state_lock);
	if (!xpon->rx_active || !xpon->mac_initialized)
		return;

	/* u32 subtraction accounts for counter wrap across activations. */
	for (i = 0; i < ARRAY_SIZE(counters); i++) {
		u32 value = airoha_gpon_read(xpon, counters[i].reg);

		xpon->stats.mib_total[counters[i].index] +=
			(u32)(value - xpon->stats.mib_last[counters[i].index]);
		xpon->stats.mib_last[counters[i].index] = value;
	}
}

static int airoha_xpon_gpon_start_mac(struct airoha_xpon *xpon)
{
	const struct airoha_xpon_identity *identity =
		&xpon->identity.active_identity;
	u8 password[10] = {};
	u8 zero_key[16] = {};
	unsigned int i;
	int ret;

	if (READ_ONCE(xpon->stopping))
		return -ESHUTDOWN;
	if (!identity->serial_configured) {
		dev_warn_ratelimited(xpon->dev,
		                     "GPON MAC held: no serial number configured\n");
		return 0;
	}

	airoha_gpon_write(xpon, AIROHA_GPON_INT_ENABLE, 0);
	ret = airoha_xpon_gpon_prepare_mac(xpon);
	if (ret)
		return ret;
	airoha_xpon_gpon_reset_activation(xpon);

	/* sn[0] in bits 31:24 feeds the hardware Serial_Number_ONU generator. */
	airoha_gpon_write(xpon, AIROHA_GPON_VENDOR_ID,
	                  get_unaligned_be32(identity->serial_number));
	airoha_gpon_write(xpon, AIROHA_GPON_VS_SN,
	                  get_unaligned_be32(identity->serial_number + 4));
	/* The 10-byte G.984.3 password is the head of the Registration-ID. */
	if (identity->registration_id_configured)
		memcpy(password, identity->registration_id, sizeof(password));
	airoha_xpon_gpon_load_aes_shadow(xpon, zero_key);

	mutex_lock(&xpon->ploam_lock);
	for (i = 0; i < AIROHA_GPON_MAX_TCONT; i++)
		xpon->gpon.tcont_alloc[i] = AIROHA_GPON_TCONT_UNASSIGNED;
	airoha_xpon_gpon_clear_tcont_table(xpon);
	mutex_unlock(&xpon->ploam_lock);
	airoha_xpon_gpon_clear_assignment(xpon);
	airoha_xpon_gpon_counters_start(xpon);

	mutex_lock(&xpon->gpon.lock);
	xpon->gpon.rx_head = 0;
	xpon->gpon.rx_tail = 0;
	atomic_set(&xpon->gpon.pending_irqs, 0);
	xpon->gpon.ber_interval_ms = 0;
	airoha_gpon_ploam_reset(xpon->gpon.ploam);
	airoha_gpon_ploam_set_identity(xpon->gpon.ploam, identity->serial_number,
	                               password);
	WRITE_ONCE(xpon->mac_initialized, true);
	/* Enter O2 before unmasking so queued PLOAMs meet an initialized FSM. */
	airoha_gpon_ploam_start(xpon->gpon.ploam);
	mutex_unlock(&xpon->gpon.lock);
	memzero_explicit(password, sizeof(password));

	airoha_gpon_write(xpon, AIROHA_GPON_INT_STATUS, U32_MAX);
	airoha_gpon_write(xpon, AIROHA_GPON_INT_ENABLE, AIROHA_GPON_INT_MASK);
	xpon->gpon.irq_enabled = true;
	xpon->lifecycle = AIROHA_XPON_PROTOCOL_ACTIVATING;
	dev_info(xpon->dev,
	         "GPON MAC started in O2: SN=%4pE%*phN (%s), password %s\n",
	         identity->serial_number, 4, identity->serial_number + 4,
	         identity->serial_source,
	         identity->registration_id_configured ? "configured" :
	                                                "zero");
	return 0;
}

static void airoha_xpon_gpon_stop_mac(struct airoha_xpon *xpon)
{
	bool initialized = xpon->mac_initialized;

	airoha_gpon_write(xpon, AIROHA_GPON_INT_ENABLE, 0);
	airoha_gpon_write(xpon, AIROHA_GPON_INT_STATUS, U32_MAX);
	xpon->gpon.irq_enabled = false;
	synchronize_irq(xpon->mac_irq);
	atomic_set(&xpon->gpon.pending_irqs, 0);

	/* The timers take gpon.lock only; state_lock may stay held. */
	cancel_delayed_work_sync(&xpon->gpon.to1_work);
	cancel_delayed_work_sync(&xpon->gpon.to2_work);
	cancel_delayed_work_sync(&xpon->gpon.ber_work);

	airoha_xpon_gpon_disarm_upstream(xpon);
	mutex_lock(&xpon->gpon.lock);
	WRITE_ONCE(xpon->mac_initialized, false);
	airoha_gpon_ploam_reset(xpon->gpon.ploam);
	xpon->gpon.rx_head = 0;
	xpon->gpon.rx_tail = 0;
	mutex_unlock(&xpon->gpon.lock);

	if (initialized) {
		airoha_xpon_gpon_counters_update(xpon);
		airoha_xpon_clear_assignment(xpon);
		airoha_xpon_gpon_reset_activation(xpon);
		mutex_lock(&xpon->ploam_lock);
		airoha_xpon_gpon_clear_tcont_table(xpon);
		mutex_unlock(&xpon->ploam_lock);
		/* Vendor shutdown order: identities, datapath, then the MBI. */
		airoha_gpon_update_bits(xpon, AIROHA_GPON_MBI_MPI_STOP,
		                        AIROHA_GPON_MBI_RX_STOP |
		                                AIROHA_GPON_MBI_TX_STOP,
		                        AIROHA_GPON_MBI_RX_STOP |
		                                AIROHA_GPON_MBI_TX_STOP);
	}
	WRITE_ONCE(xpon->onu_state, AIROHA_XGPON_O1);
	airoha_xpon_leds_update(xpon);
}

int airoha_xpon_gpon_init(struct airoha_xpon *xpon)
{
	unsigned int i;

	mutex_init(&xpon->gpon.lock);
	INIT_DELAYED_WORK(&xpon->gpon.to1_work, airoha_xpon_gpon_to1_work);
	INIT_DELAYED_WORK(&xpon->gpon.to2_work, airoha_xpon_gpon_to2_work);
	INIT_DELAYED_WORK(&xpon->gpon.ber_work, airoha_xpon_gpon_ber_work);
	atomic_set(&xpon->gpon.pending_irqs, 0);
	for (i = 0; i < AIROHA_GPON_MAX_TCONT; i++)
		xpon->gpon.tcont_alloc[i] = AIROHA_GPON_TCONT_UNASSIGNED;

	xpon->gpon.ploam = airoha_gpon_ploam_alloc(&airoha_xpon_gpon_ploam_ops,
	                                           xpon);
	if (!xpon->gpon.ploam)
		return -ENOMEM;
	return devm_add_action_or_reset(
		xpon->dev, (void (*)(void *))airoha_gpon_ploam_free,
		xpon->gpon.ploam);
}

int airoha_xpon_gpon_prepare(struct airoha_xpon *xpon)
{
	/* Hold the GPON MAC quiet during PMA initialization. */
	airoha_gpon_write(xpon, AIROHA_GPON_INT_ENABLE, 0);
	airoha_gpon_update_bits(xpon, AIROHA_GPON_MBI_MPI_STOP,
	                        AIROHA_GPON_MBI_RX_STOP | AIROHA_GPON_MBI_TX_STOP,
	                        AIROHA_GPON_MBI_RX_STOP | AIROHA_GPON_MBI_TX_STOP);
	xpon->gpon.irq_enabled = false;
	xpon->gpon.restart_after = jiffies;
	xpon->gpon.to1_failures = 0;
	xpon->lifecycle = AIROHA_XPON_WAIT_OPTICAL_SIGNAL;
	return 0;
}

int airoha_xpon_gpon_start_rx(struct airoha_xpon *xpon)
{
	bool retrain = xpon->pcs_profile_valid &&
	               xpon->pcs_profile == AIROHA_PCS_PON_MODE_GPON;
	int ret;

	if (retrain) {
		ret = airoha_pcs_pon_retrain_rx(xpon->pcs);
	} else {
		ret = airoha_pcs_pon_config_rx(
			xpon->pcs, AIROHA_PCS_PON_MODE_GPON,
			xpon->frontend_link.pma_xpon_setting0,
			xpon->frontend_link.pma_xpon_setting1);
		if (!ret) {
			xpon->pcs_profile = AIROHA_PCS_PON_MODE_GPON;
			xpon->pcs_profile_valid = true;
		}
	}
	if (ret)
		return ret;
	xpon->lifecycle = AIROHA_XPON_PMA_CONFIGURED;

	airoha_xpon_gpon_phy_init(xpon);
	xpon->rx_active = true;
	xpon->stats.rx_start_count++;
	xpon->no_sync_since = jiffies;
	xpon->lifecycle = AIROHA_XPON_WAIT_LINE_SYNC;
	dev_info(xpon->dev, "GPON RX started (%s), burst TX remains disabled\n",
	         retrain ? "retrain" : "full PMA setup");
	return 0;
}

void airoha_xpon_gpon_stop_rx(struct airoha_xpon *xpon)
{
	int ret;

	airoha_xpon_gpon_stop_mac(xpon);
	ret = airoha_pcs_pon_stop_rx(xpon->pcs);
	if (ret)
		dev_warn_ratelimited(xpon->dev, "PON PMA PLUG_OUT failed: %d\n",
		                     ret);
	WRITE_ONCE(xpon->gpon.phy_ready, false);
	xpon->burst_profile_programmed = false;
	xpon->rx_active = false;
	xpon->lifecycle = AIROHA_XPON_WAIT_OPTICAL_SIGNAL;
}

void airoha_xpon_gpon_restart_mac(struct airoha_xpon *xpon, const char *reason)
{
	airoha_xpon_gpon_stop_mac(xpon);
	xpon->gpon.restart_after =
		jiffies + msecs_to_jiffies(AIROHA_GPON_RESTART_DELAY_MS);
	xpon->lifecycle = AIROHA_XPON_WAIT_LINE_SYNC;
	dev_info(xpon->dev, "GPON MAC epoch reset (%s); PHY RX retained\n",
	         reason);
}

static void airoha_xpon_gpon_recover_no_sync(struct airoha_xpon *xpon,
                                             unsigned long *delay)
{
	unsigned long deadline;
	bool full_reinit;
	int ret;

	if (!xpon->no_sync_since)
		xpon->no_sync_since = jiffies;
	deadline = xpon->no_sync_since +
	           msecs_to_jiffies(AIROHA_XPON_NO_SYNC_RECOVERY_MS);
	if (time_before(jiffies, deadline)) {
		if (time_before(deadline, jiffies + *delay))
			*delay = deadline - jiffies;
		return;
	}

	xpon->stats.no_ready_recovery_count++;
	full_reinit = (xpon->stats.no_ready_recovery_count + 3) %
	                      AIROHA_XPON_FULL_REINIT_PERIOD ==
	              0;
	airoha_xpon_gpon_stop_rx(xpon);
	if (full_reinit) {
		xpon->pcs_profile_valid = false;
		xpon->stats.full_reinit_count++;
	}
	dev_warn_ratelimited(xpon->dev,
	                     "optical signal present without GPON PHY ready; %s PMA recovery (%u)\n",
	                     full_reinit ? "full" : "short",
	                     xpon->stats.no_ready_recovery_count);
	ret = airoha_xpon_gpon_start_rx(xpon);
	if (ret) {
		xpon->last_start_error = ret;
		xpon->lifecycle = AIROHA_XPON_ERROR;
		*delay = msecs_to_jiffies(AIROHA_XPON_RETRAIN_RETRY_MS);
	}
}

void airoha_xpon_gpon_advance(struct airoha_xpon *xpon, u32 phy_events,
                              unsigned long *delay)
{
	bool ready;
	int ret;

	if (!xpon->rx_active) {
		ret = airoha_xpon_gpon_start_rx(xpon);
		if (ret) {
			xpon->last_start_error = ret;
			xpon->lifecycle = AIROHA_XPON_ERROR;
			*delay = msecs_to_jiffies(AIROHA_XPON_RETRAIN_RETRY_MS);
			dev_err_ratelimited(xpon->dev,
			                    "failed to start GPON RX: %d; retrying\n",
			                    ret);
		} else {
			xpon->last_start_error = 0;
		}
		return;
	}

	ready = airoha_xpon_gpon_phy_ready(xpon);
	WRITE_ONCE(xpon->gpon.phy_ready, ready);
	if (ready) {
		xpon->no_sync_since = 0;
		xpon->stats.no_ready_recovery_count = 0;
		if (xpon->mac_initialized)
			return;
		if (time_before(jiffies, xpon->gpon.restart_after)) {
			*delay = xpon->gpon.restart_after - jiffies;
			return;
		}
		ret = airoha_xpon_gpon_start_mac(xpon);
		if (ret) {
			xpon->last_start_error = ret;
			xpon->lifecycle = AIROHA_XPON_ERROR;
			*delay = msecs_to_jiffies(AIROHA_XPON_RETRAIN_RETRY_MS);
		}
		return;
	}

	if (xpon->mac_initialized) {
		/* LOS/LOF in O5 enters O6; TO2 resets without a Popup. */
		mutex_lock(&xpon->gpon.lock);
		airoha_gpon_ploam_notify_los(xpon->gpon.ploam);
		mutex_unlock(&xpon->gpon.lock);
		return;
	}

	airoha_xpon_gpon_recover_no_sync(xpon, delay);
}

void airoha_xpon_gpon_debug(struct airoha_xpon *xpon, struct seq_file *m)
{
	seq_printf(m,
	           "gpon: state=O%u onu_id=%u omcc=%s%u eqd=%u/%u phy_ready=%u int=0x%08x/0x%08x mbi=0x%08x\n",
	           airoha_gpon_ploam_state(xpon->gpon.ploam),
	           airoha_gpon_ploam_onu_id(xpon->gpon.ploam),
	           xpon->gpon.omcc_valid ? "" : "none/", xpon->gpon.omcc_port,
	           xpon->gpon.byte_delay, xpon->gpon.bit_delay,
	           READ_ONCE(xpon->gpon.phy_ready),
	           airoha_gpon_read(xpon, AIROHA_GPON_INT_STATUS),
	           airoha_gpon_read(xpon, AIROHA_GPON_INT_ENABLE),
	           airoha_gpon_read(xpon, AIROHA_GPON_MBI_MPI_STOP));
	seq_printf(m,
	           "gpon: rx_drops=%u fastpath=%u ploamu_dropped=%u to1=%u to2=%u deactivate=%u rei=%u bip=%llu crc_err=%u\n",
	           xpon->gpon.rx_drops, xpon->gpon.assign_onu_fastpath,
	           xpon->gpon.ploamu_dropped, xpon->gpon.to1_expired,
	           xpon->gpon.to2_expired, xpon->gpon.deactivations,
	           xpon->gpon.rei_sent, xpon->gpon.bip_total,
	           airoha_gpon_read(xpon, AIROHA_GPON_DBG_RX_CRC_ERR_CNT));
}
