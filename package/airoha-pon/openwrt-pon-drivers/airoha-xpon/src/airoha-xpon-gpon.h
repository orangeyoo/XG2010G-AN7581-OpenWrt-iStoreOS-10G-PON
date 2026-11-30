/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _AIROHA_XPON_GPON_H_
#define _AIROHA_XPON_GPON_H_

#include <linux/bits.h>
#include <linux/interrupt.h>
#include <linux/types.h>

#include "airoha-xpon-netlink.h"

struct airoha_xpon;
struct seq_file;

/*
 * AN7581 1G GPON MAC ("gpon" window, 0x1fb64000). Layout and AN7581 values
 * follow the Sirherobrine23 airoha_kernel port of the EN7523/EN7581 vendor
 * xpon_1g stack.
 */
#define AIROHA_GPON_ONU_ID              0x000
#define AIROHA_GPON_GBL_CFG             0x004
#define AIROHA_GPON_INT_STATUS          0x008
#define AIROHA_GPON_INT_ENABLE          0x00c
#define AIROHA_GPON_TCONT_ID_0_1        0x020
#define AIROHA_GPON_GEM_PORT_CFG        0x040
#define AIROHA_GPON_GEM_PORT_STS        0x044
#define AIROHA_GPON_OMCI_ID             0x048
#define AIROHA_GPON_PLOAMU_FIFO_STS     0x050
#define AIROHA_GPON_PLOAMU_WDATA        0x054
#define AIROHA_GPON_PLOAMD_FIFO_STS     0x058
#define AIROHA_GPON_PLOAMD_RDATA        0x05c
#define AIROHA_GPON_AES_CFG             0x060
#define AIROHA_GPON_AES_SHADOW_KEY0     0x074
#define AIROHA_GPON_PLOU_GUARD_BIT      0x094
#define AIROHA_GPON_PLOU_PRMBL_TYPE1_2  0x098
#define AIROHA_GPON_PLOU_PRMBL_TYPE3    0x09c
#define AIROHA_GPON_PRE_ASSIGNED_DLY    0x0a4
#define AIROHA_GPON_EQD                 0x0a8
#define AIROHA_GPON_RSP_TIME            0x0ac
#define AIROHA_GPON_VENDOR_ID           0x0b0
#define AIROHA_GPON_VS_SN               0x0b4
#define AIROHA_GPON_SN_MSG_CFG          0x0b8
#define AIROHA_GPON_ACTIVATION_ST       0x0bc
#define AIROHA_GPON_MBI_MPI_STOP        0x160
#define AIROHA_GPON_TCONT_ID_16_31_CFG  0x180
#define AIROHA_GPON_TCONT_ID_16_31_STS  0x184
#define AIROHA_GPON_DBG_DLY             0x208
#define AIROHA_GPON_DBG_IDLE_GEM_THLD   0x20c
#define AIROHA_GPON_DBG_BWM_FILTER_CTRL 0x220
#define AIROHA_GPON_DBG_GRP_0           0x228
#define AIROHA_GPON_DBG_GRP_1           0x22c
#define AIROHA_GPON_DBG_RX_GEM_CNT      0x300
#define AIROHA_GPON_DBG_RX_CRC_ERR_CNT  0x304
#define AIROHA_GPON_DBG_RX_GTC_CNT      0x308
#define AIROHA_GPON_DBG_TX_GEM_CNT      0x30c
#define AIROHA_GPON_DBG_TX_BST_CNT      0x310
#define AIROHA_GPON_DBG_TX_SYNC_OFFSET  0x35c

#define AIROHA_GPON_ONU_ID_VALID        BIT(15)
#define AIROHA_GPON_ONU_ID_MASK         GENMASK(7, 0)
#define AIROHA_GPON_GBL_US_FEC_EN       BIT(16)
#define AIROHA_GPON_GBL_SR_BLK_SIZE     GENMASK(7, 0)
/* bitrev8(round(2048 / 48)): the vendor 48-byte DBRu block. */
#define AIROHA_GPON_DBRU_BLOCK_48B      0xd4

#define AIROHA_GPON_INT_PLOAMD_RECV     BIT(0)
#define AIROHA_GPON_INT_SN_REQ_RECV     BIT(2)
#define AIROHA_GPON_INT_SN_SEND_O3      BIT(3)
#define AIROHA_GPON_INT_RANGING_REQ     BIT(4)
#define AIROHA_GPON_INT_SN_SEND_O4      BIT(5)
#define AIROHA_GPON_INT_SN_REQ_CRS      BIT(6)
#define AIROHA_GPON_INT_LOSS_GEM_DEL    BIT(7)
#define AIROHA_GPON_INT_AES_SWITCH_DONE BIT(8)
#define AIROHA_GPON_INT_DYING_GASP      BIT(11)
#define AIROHA_GPON_INT_TX_LATE_START   BIT(19)
/* AN7581 reports a zero grant on bit 15, so it stays masked. */
#define AIROHA_GPON_INT_MASK                                              \
	(AIROHA_GPON_INT_PLOAMD_RECV | AIROHA_GPON_INT_SN_REQ_RECV |      \
	 AIROHA_GPON_INT_SN_SEND_O3 | AIROHA_GPON_INT_RANGING_REQ |       \
	 AIROHA_GPON_INT_SN_SEND_O4 | AIROHA_GPON_INT_SN_REQ_CRS |        \
	 AIROHA_GPON_INT_LOSS_GEM_DEL | AIROHA_GPON_INT_AES_SWITCH_DONE | \
	 AIROHA_GPON_INT_DYING_GASP | AIROHA_GPON_INT_TX_LATE_START)

#define AIROHA_GPON_GEM_CMD_WRITE       BIT(31)
#define AIROHA_GPON_GEM_ENCRYPT         BIT(17)
#define AIROHA_GPON_GEM_VALID           BIT(16)
#define AIROHA_GPON_GEM_CMD_DONE        BIT(31)
#define AIROHA_GPON_GEM_STS_ENCRYPT     BIT(1)
#define AIROHA_GPON_GEM_STS_VALID       BIT(0)
#define AIROHA_GPON_GEM_ID_MASK         GENMASK(11, 0)

#define AIROHA_GPON_TCONT_ID_MASK       GENMASK(11, 0)
#define AIROHA_GPON_TCONT0_VALID        BIT(15)
#define AIROHA_GPON_TCONT1_SHIFT        16
#define AIROHA_GPON_TCONT1_VALID        BIT(31)
#define AIROHA_GPON_TCONT16_CMD_EXEC    BIT(31)
#define AIROHA_GPON_TCONT16_VALID       BIT(27)
#define AIROHA_GPON_TCONT16_IDX_SHIFT   16
#define AIROHA_GPON_TCONT16_CMD_DONE    BIT(31)

#define AIROHA_GPON_FIFO_COUNT          GENMASK(7, 0)
#define AIROHA_GPON_OMCI_PORT_VALID     BIT(16)
#define AIROHA_GPON_OMCI_PORT_MASK      GENMASK(11, 0)
#define AIROHA_GPON_AES_SWITCH_MASK     GENMASK(29, 0)
#define AIROHA_GPON_PRE_DLY_EN          BIT(31)
#define AIROHA_GPON_PRE_DLY_MASK        GENMASK(15, 0)

#define AIROHA_GPON_MBI_RX_STOP         BIT(0)
#define AIROHA_GPON_DEL_RX_STOP         BIT(4)
#define AIROHA_GPON_MBI_TX_STOP         BIT(8)

/* SCU RSTCTRL1[31] resets the shared 1G xPON MAC. */
#define AIROHA_GPON_SCU_RSTCTRL1        0x834
#define AIROHA_GPON_SCU_MAC_RESET       BIT(31)

#define AIROHA_GPON_DBG_DLY_FINE_INT    GENMASK(15, 8)
#define AIROHA_GPON_DBG_DLY_FINE_DEFAULT 0x0d
#define AIROHA_GPON_BWM_LEN_VALID_CHECK BIT(17)
#define AIROHA_GPON_TX_SYNC_OFFSET_MASK GENMASK(1, 0)

#define AIROHA_GPON_SN_REQ_THR_MASK     GENMASK(31, 24)
#define AIROHA_GPON_SN_RANDOM_DLY_MASK  GENMASK(11, 0)
#define AIROHA_GPON_SN_REQ_THRESHOLD    10

/*
 * G_RSP_TIME in 32-bit units at 1.24416 Gbit/s: 0x058b while reset or in
 * O1, 0x0577 for EN7523-generation activation from O2.
 */
#define AIROHA_GPON_RSP_TIME_RESET      0x058b
#define AIROHA_GPON_RSP_TIME_ACTIVATION 0x0577
#define AIROHA_GPON_IDLE_GEM_THRESHOLD  0x001a
/* Fallback burst guard when the OLT announces none. */
#define AIROHA_GPON_GUARD_BITS_DEFAULT  20

/* GEPON digital PHY ("pon-phy" window) registers used in GPON mode. */
#define AIROHA_GPON_PHY_SET5            0x0110
#define AIROHA_GPON_PHY_SET5_BIT_DELAY  GENMASK(21, 19)
#define AIROHA_GPON_PHY_SET5_BIT_DLY_EN BIT(23)
#define AIROHA_GPON_PHY_FW_READY        0x0104
#define AIROHA_GPON_PHY_FW_READY_BIT    BIT(0)
#define AIROHA_GPON_PHY_RX_CNT_ENABLE   0x0230
#define AIROHA_GPON_PHY_RX_CNT_CTRL     0x0234
#define AIROHA_GPON_PHY_RX_BIP_COUNTER  0x024c
#define AIROHA_GPON_PHY_RX_BIP_LATCH    BIT(2)
#define AIROHA_GPON_PHY_RX_BIP_CLEAR    BIT(3)
#define AIROHA_GPON_PHY_RX_CNT_EN_MASK  GENMASK(2, 0)
#define AIROHA_GPON_PHY_PREAMBLE        0x0400
#define AIROHA_GPON_PHY_DELIMITER_GUARD 0x0404
#define AIROHA_GPON_PHY_EXT_PREAMBLE    0x0408
#define AIROHA_GPON_PHY_TX_CNT_CTRL     0x0424
#define AIROHA_GPON_PHY_TX_CNT_ENABLE   BIT(3)
#define AIROHA_GPON_PHY_PRE_GUARD       GENMASK(7, 0)
#define AIROHA_GPON_PHY_PRE_T1          GENMASK(15, 8)
#define AIROHA_GPON_PHY_PRE_T2          GENMASK(23, 16)
#define AIROHA_GPON_PHY_PRE_T3          GENMASK(31, 24)
#define AIROHA_GPON_PHY_EXT_O3_O4       GENMASK(7, 0)
#define AIROHA_GPON_PHY_EXT_O5          GENMASK(15, 8)
#define AIROHA_GPON_PHY_EXT_MODE        BIT(16)
#define AIROHA_GPON_PHY_EXT_OPER        GENMASK(18, 17)
#define AIROHA_GPON_PHY_OPER_RANGING    1
#define AIROHA_GPON_PHY_OPER_OPERATION  2
#define AIROHA_GPON_PHY_TX_EN_PATTERN   0xaa
#define AIROHA_GPON_PHY_DELIMITER_DEFAULT 0xaaab5983

#define AIROHA_GPON_MAX_TCONT           32
#define AIROHA_GPON_MAX_GEM             4096
#define AIROHA_GPON_TCONT_UNASSIGNED    0xffff
#define AIROHA_GPON_RX_QUEUE_LEN        128

bool airoha_xpon_mode_is_gpon(enum airoha_xpon_mode mode);
int airoha_xpon_gpon_init(struct airoha_xpon *xpon);
int airoha_xpon_gpon_prepare(struct airoha_xpon *xpon);
int airoha_xpon_gpon_start_rx(struct airoha_xpon *xpon);
void airoha_xpon_gpon_stop_rx(struct airoha_xpon *xpon);
void airoha_xpon_gpon_mask_irqs(struct airoha_xpon *xpon);
bool airoha_xpon_gpon_los(struct airoha_xpon *xpon);
bool airoha_xpon_gpon_phy_ready(struct airoha_xpon *xpon);
irqreturn_t airoha_xpon_gpon_irq_fast(struct airoha_xpon *xpon);
irqreturn_t airoha_xpon_gpon_irq(struct airoha_xpon *xpon);
void airoha_xpon_gpon_restart_mac(struct airoha_xpon *xpon, const char *reason);
void airoha_xpon_gpon_advance(struct airoha_xpon *xpon, u32 phy_events,
                              unsigned long *delay);
void airoha_xpon_gpon_counters_update(struct airoha_xpon *xpon);
void airoha_xpon_gpon_disarm_upstream(struct airoha_xpon *xpon);
void airoha_xpon_gpon_clear_assignment(struct airoha_xpon *xpon);
void airoha_xpon_gpon_update_omci_link(struct airoha_xpon *xpon);
u16 airoha_xpon_gpon_omcc_id(struct airoha_xpon *xpon);
int airoha_xpon_gpon_set_tcont(struct airoha_xpon *xpon, u8 index,
                               u16 alloc_id, bool valid);
int airoha_xpon_gpon_get_tcont(struct airoha_xpon *xpon, u8 index,
                               u16 *alloc_id, bool *valid);
int airoha_xpon_gpon_set_gem(struct airoha_xpon *xpon, u16 gem_id, bool valid);
void airoha_xpon_gpon_debug(struct airoha_xpon *xpon, struct seq_file *m);

#endif
