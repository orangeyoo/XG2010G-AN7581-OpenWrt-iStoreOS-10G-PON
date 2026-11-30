/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * ITU-T G.984.3 GPON PLOAM ONU state machine.
 *
 * Ported from the Sirherobrine23 airoha_kernel fork (drivers/net/ethernet/
 * airoha/airoha_ploam.c, GPON part) for the airoha-xpon module. The
 * protocol layer owns O1..O7 and message decoding; every hardware effect is
 * delegated to struct airoha_gpon_ploam_ops.
 */
#ifndef _AIROHA_XPON_GPON_PLOAM_H_
#define _AIROHA_XPON_GPON_PLOAM_H_

#include <linux/types.h>

#define AIROHA_GPON_PLOAM_WORDS       3
#define AIROHA_GPON_PLOAM_CONTENT_LEN 10

#define AIROHA_GPON_PLOAM_ONU_BCAST      0xff
#define AIROHA_GPON_PLOAM_ONU_UNASSIGNED 0xff

/* Downstream message identifiers, G.984.3 Table 9-1. */
#define AIROHA_GPON_PLOAMD_UPSTREAM_OVERHEAD  0x01
#define AIROHA_GPON_PLOAMD_ASSIGN_ONU_ID      0x03
#define AIROHA_GPON_PLOAMD_RANGING_TIME       0x04
#define AIROHA_GPON_PLOAMD_DEACTIVATE_ONU_ID  0x05
#define AIROHA_GPON_PLOAMD_DISABLE_SN         0x06
#define AIROHA_GPON_PLOAMD_ENCRYPTED_PORT_ID  0x08
#define AIROHA_GPON_PLOAMD_REQUEST_PASSWORD   0x09
#define AIROHA_GPON_PLOAMD_ASSIGN_ALLOC_ID    0x0a
#define AIROHA_GPON_PLOAMD_POPUP              0x0c
#define AIROHA_GPON_PLOAMD_REQUEST_KEY        0x0d
#define AIROHA_GPON_PLOAMD_CONFIGURE_PORT_ID  0x0e
#define AIROHA_GPON_PLOAMD_PEE                0x0f
#define AIROHA_GPON_PLOAMD_CHANGE_POWER_LEVEL 0x10
#define AIROHA_GPON_PLOAMD_PST                0x11
#define AIROHA_GPON_PLOAMD_BER_INTERVAL       0x12
#define AIROHA_GPON_PLOAMD_KEY_SWITCHING_TIME 0x13
#define AIROHA_GPON_PLOAMD_EXTENDED_BURST_LEN 0x14
#define AIROHA_GPON_PLOAMD_PON_ID             0x15
#define AIROHA_GPON_PLOAMD_SWIFT_POPUP        0x16
#define AIROHA_GPON_PLOAMD_RANGING_ADJUSTMENT 0x17
#define AIROHA_GPON_PLOAMD_SLEEP_ALLOW        0x18

/* Disable_Serial_Number modes. */
#define AIROHA_GPON_DISABLE_DENIED          0xff
#define AIROHA_GPON_DISABLE_DENIED_ALL      0xf0
#define AIROHA_GPON_DISABLE_PARTICIPATE     0x00
#define AIROHA_GPON_DISABLE_PARTICIPATE_ALL 0x0f

/* Upstream message identifiers, G.984.3 Table 9-2. */
#define AIROHA_GPON_PLOAMU_SERIAL_NUMBER_ONU 0x01
#define AIROHA_GPON_PLOAMU_PASSWORD          0x02
#define AIROHA_GPON_PLOAMU_DYING_GASP        0x03
#define AIROHA_GPON_PLOAMU_NO_MESSAGE        0x04
#define AIROHA_GPON_PLOAMU_ENCRYPT_KEY       0x05
#define AIROHA_GPON_PLOAMU_REI               0x08
#define AIROHA_GPON_PLOAMU_ACK               0x09

/* ONU activation states; the values match G_ACTIVATION_ST[2:0]. */
enum airoha_gpon_state {
	AIROHA_GPON_O1 = 1,
	AIROHA_GPON_O2,
	AIROHA_GPON_O3,
	AIROHA_GPON_O4,
	AIROHA_GPON_O5,
	AIROHA_GPON_O6,
	AIROHA_GPON_O7,
};

/* One PLOAM body as three FIFO words, first wire octet in bits 31:24. */
struct airoha_gpon_ploam_msg {
	u32 value[AIROHA_GPON_PLOAM_WORDS];
};

/*
 * Hardware callbacks. They run in process context under the GPON owner's
 * lock and must not reenter the protocol, except deactivate(), which only
 * schedules the reset.
 */
struct airoha_gpon_ploam_ops {
	void (*send_upstream)(void *priv, const struct airoha_gpon_ploam_msg *msg,
	                      int times);
	void (*set_onu_id)(void *priv, u8 onu_id);
	void (*set_eqd_o4)(void *priv, u32 byte_delay, u32 bit_delay);
	void (*adjust_eqd_o5)(void *priv, u32 new_eqd);
	void (*enable_us_fec)(void *priv);
	void (*set_overhead)(void *priv, u8 guard_bits, u8 t1_pbits, u8 t2_pbits,
	                     u8 t3_pbits, const u8 delim[3], bool delay_mode,
	                     u16 delay_time);
	void (*set_t3_preamble)(void *priv, u8 o3_t3, u8 o5_t3);
	void (*set_key_switch_time)(void *priv, u32 superframe);
	void (*request_new_key)(void *priv, u8 key[16]);
	void (*set_ber_interval)(void *priv, u32 interval_ms);
	int (*set_omci_gem)(void *priv, u16 gem_port_id, bool valid);
	void (*set_gem_encryption)(void *priv, u16 port_id, u8 encrypt_mode);
	void (*set_alloc_id)(void *priv, u16 alloc_id, bool allocate);
	void (*state_changed)(void *priv, enum airoha_gpon_state state);
	void (*deactivate)(void *priv);
};

struct airoha_gpon_ploam;

struct airoha_gpon_ploam *
airoha_gpon_ploam_alloc(const struct airoha_gpon_ploam_ops *ops, void *priv);
void airoha_gpon_ploam_free(struct airoha_gpon_ploam *pp);
void airoha_gpon_ploam_set_identity(struct airoha_gpon_ploam *pp,
                                    const u8 sn[8], const u8 passwd[10]);
void airoha_gpon_ploam_reset(struct airoha_gpon_ploam *pp);
void airoha_gpon_ploam_start(struct airoha_gpon_ploam *pp);
void airoha_gpon_ploam_receive(struct airoha_gpon_ploam *pp,
                               const struct airoha_gpon_ploam_msg *msg);
void airoha_gpon_ploam_notify_ber(struct airoha_gpon_ploam *pp, u32 bip_count);
void airoha_gpon_ploam_notify_los(struct airoha_gpon_ploam *pp);
enum airoha_gpon_state
airoha_gpon_ploam_state(const struct airoha_gpon_ploam *pp);
u8 airoha_gpon_ploam_onu_id(const struct airoha_gpon_ploam *pp);
u32 airoha_gpon_ploam_eqd(const struct airoha_gpon_ploam *pp);

#endif
