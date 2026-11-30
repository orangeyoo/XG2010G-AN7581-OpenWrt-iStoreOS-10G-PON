// SPDX-License-Identifier: GPL-2.0-only
/*
 * ITU-T G.984.3 GPON PLOAM ONU state machine (O1..O7).
 *
 * Ported from the Sirherobrine23 airoha_kernel fork (airoha_ploam.c, GPON
 * engine). Includes the EN7521 PLOAM deduplication filter: of consecutive
 * identical messages only every third is processed. For Ranging_Time the
 * ONU-ID, message type and first five content bytes are compared, matching
 * the vendor seven-byte comparison.
 */

#include <linux/slab.h>
#include <linux/string.h>
#include <linux/unaligned.h>

#include "airoha-xpon-gpon-ploam.h"

/* Number of copies used by the EN7523 vendor activation path. */
#define AIROHA_GPON_PLOAM_REPEATS 3

struct airoha_gpon_ploam {
	const struct airoha_gpon_ploam_ops *ops;
	void *priv;

	enum airoha_gpon_state state;
	u8 onu_id;
	/* Sticky: only Disable_Serial_Number PARTICIPATE clears it. */
	bool emergency_state;

	u8 sn[8];
	u8 passwd[10];

	u8 aes_key[16];
	u8 key_idx;

	/* BER REI sequence number (4-bit, wraps at 16). */
	u8 rei_seq;
	/* Current EqD for O5 incremental adjustment. */
	u32 eqd;

	struct airoha_gpon_ploam_msg dedup_prev;
	bool dedup_prev_valid;
	u32 dedup_same_cnt;
};

/* Wire layout: ONU-ID, message type, ten content octets (big endian). */
static void airoha_gpon_ploam_unpack(const struct airoha_gpon_ploam_msg *msg,
                                     u8 *onu_id, u8 *type,
                                     u8 content[AIROHA_GPON_PLOAM_CONTENT_LEN])
{
	u8 body[AIROHA_GPON_PLOAM_WORDS * 4];
	int i;

	for (i = 0; i < AIROHA_GPON_PLOAM_WORDS; i++)
		put_unaligned_be32(msg->value[i], body + i * 4);
	*onu_id = body[0];
	*type = body[1];
	memcpy(content, body + 2, AIROHA_GPON_PLOAM_CONTENT_LEN);
}

static void airoha_gpon_ploam_pack(struct airoha_gpon_ploam_msg *msg, u8 onu_id,
                                   u8 type,
                                   const u8 content[AIROHA_GPON_PLOAM_CONTENT_LEN])
{
	u8 body[AIROHA_GPON_PLOAM_WORDS * 4];
	int i;

	body[0] = onu_id;
	body[1] = type;
	memcpy(body + 2, content, AIROHA_GPON_PLOAM_CONTENT_LEN);
	for (i = 0; i < AIROHA_GPON_PLOAM_WORDS; i++)
		msg->value[i] = get_unaligned_be32(body + i * 4);
}

static bool airoha_gpon_ploam_suppress(struct airoha_gpon_ploam *pp,
                                       const struct airoha_gpon_ploam_msg *msg,
                                       u8 type)
{
	bool same;

	if (!pp->dedup_prev_valid) {
		pp->dedup_prev = *msg;
		pp->dedup_prev_valid = true;
		pp->dedup_same_cnt = 1;
		return false;
	}

	if (type == AIROHA_GPON_PLOAMD_RANGING_TIME)
		same = msg->value[0] == pp->dedup_prev.value[0] &&
		       (msg->value[1] >> 8) == (pp->dedup_prev.value[1] >> 8);
	else
		same = msg->value[0] == pp->dedup_prev.value[0] &&
		       msg->value[1] == pp->dedup_prev.value[1] &&
		       msg->value[2] == pp->dedup_prev.value[2];

	pp->dedup_prev = *msg;
	if (!same) {
		pp->dedup_same_cnt = 1;
		return false;
	}

	/* Pass same_cnt 1, 4, 7, ...; suppress the other two of each triple. */
	pp->dedup_same_cnt++;
	return (pp->dedup_same_cnt % 3) != 1;
}

static void airoha_gpon_ploam_send(struct airoha_gpon_ploam *pp, u8 type,
                                   const u8 content[AIROHA_GPON_PLOAM_CONTENT_LEN],
                                   int times)
{
	struct airoha_gpon_ploam_msg msg;

	airoha_gpon_ploam_pack(&msg, pp->onu_id, type, content);
	pp->ops->send_upstream(pp->priv, &msg, times);
}

/* Acknowledge with the downstream ONU-ID, type and content[0..6]. */
static void airoha_gpon_ploam_send_ack(struct airoha_gpon_ploam *pp, u8 onu_id,
                                       u8 type,
                                       const u8 c[AIROHA_GPON_PLOAM_CONTENT_LEN])
{
	u8 content[AIROHA_GPON_PLOAM_CONTENT_LEN] = {};

	content[0] = type;
	content[1] = onu_id;
	content[2] = type;
	memcpy(&content[3], c, 7);
	airoha_gpon_ploam_send(pp, AIROHA_GPON_PLOAMU_ACK, content,
	                       AIROHA_GPON_PLOAM_REPEATS);
}

static void airoha_gpon_ploam_send_password(struct airoha_gpon_ploam *pp)
{
	u8 content[AIROHA_GPON_PLOAM_CONTENT_LEN] = {};

	memcpy(content, pp->passwd, sizeof(pp->passwd));
	airoha_gpon_ploam_send(pp, AIROHA_GPON_PLOAMU_PASSWORD, content,
	                       AIROHA_GPON_PLOAM_REPEATS);
}

static void airoha_gpon_ploam_send_rei(struct airoha_gpon_ploam *pp,
                                       u32 bip_count)
{
	u8 content[AIROHA_GPON_PLOAM_CONTENT_LEN] = {};

	put_unaligned_be32(bip_count, &content[0]);
	content[4] = pp->rei_seq & 0x0f;
	pp->rei_seq = (pp->rei_seq + 1) & 0x0f;
	airoha_gpon_ploam_send(pp, AIROHA_GPON_PLOAMU_REI, content, 1);
}

/* Two fragments of eight key bytes: key index, fragment index, key bytes. */
static void airoha_gpon_ploam_send_encrypt_key(struct airoha_gpon_ploam *pp)
{
	u8 content[AIROHA_GPON_PLOAM_CONTENT_LEN] = {};
	int i;

	for (i = 0; i < 2; i++) {
		content[0] = pp->key_idx;
		content[1] = i;
		memcpy(&content[2], pp->aes_key + i * 8, 8);
		airoha_gpon_ploam_send(pp, AIROHA_GPON_PLOAMU_ENCRYPT_KEY, content,
		                       AIROHA_GPON_PLOAM_REPEATS);
	}
}

static void airoha_gpon_ploam_set_state(struct airoha_gpon_ploam *pp,
                                        enum airoha_gpon_state state)
{
	if (pp->state == state)
		return;

	/*
	 * Entering O3 does not queue Serial_Number_ONU: the MAC builds it from
	 * G_VENDOR_ID/G_VS_SN/G_SN_MSG_CFG inside the OLT serial-number grant.
	 */
	pp->state = state;
	pp->ops->state_changed(pp->priv, state);
}

static void airoha_gpon_ploam_upstream_overhead(struct airoha_gpon_ploam *pp,
                                                u8 onu_id,
                                                const u8 c[AIROHA_GPON_PLOAM_CONTENT_LEN])
{
	if (onu_id != AIROHA_GPON_PLOAM_ONU_BCAST || pp->state != AIROHA_GPON_O2)
		return;

	/*
	 * c[0]=guard bits, c[1..3]=T1/T2/T3 preamble bits, c[4..6]=delimiter,
	 * c[7] bit 5=pre-assigned delay mode, c[8..9]=pre-assigned delay.
	 */
	pp->ops->set_overhead(pp->priv, c[0], c[1], c[2], c[3], &c[4],
	                      (c[7] >> 5) & 1, ((u16)c[8] << 8) | c[9]);
	airoha_gpon_ploam_set_state(pp, AIROHA_GPON_O3);
}

static void airoha_gpon_ploam_assign_onu_id(struct airoha_gpon_ploam *pp,
                                            u8 onu_id,
                                            const u8 c[AIROHA_GPON_PLOAM_CONTENT_LEN])
{
	if (onu_id != AIROHA_GPON_PLOAM_ONU_BCAST || pp->state != AIROHA_GPON_O3)
		return;
	/* c[0]=new ONU-ID, c[1..8]=serial number. */
	if (memcmp(&c[1], pp->sn, sizeof(pp->sn)))
		return;

	airoha_gpon_ploam_set_state(pp, AIROHA_GPON_O4);
	pp->onu_id = c[0];
	pp->ops->set_onu_id(pp->priv, pp->onu_id);
}

static void airoha_gpon_ploam_ranging_time(struct airoha_gpon_ploam *pp,
                                           const u8 c[AIROHA_GPON_PLOAM_CONTENT_LEN])
{
	u32 eqd;

	if (pp->state != AIROHA_GPON_O4 && pp->state != AIROHA_GPON_O5)
		return;
	/* c[0] bit 0 selects the protection path EqD, which is ignored. */
	if (c[0] & 1)
		return;

	eqd = get_unaligned_be32(&c[1]);
	if (pp->state == AIROHA_GPON_O4) {
		pp->eqd = eqd;
		pp->ops->set_eqd_o4(pp->priv, eqd & ~7u, eqd & 7u);
		pp->ops->enable_us_fec(pp->priv);
		airoha_gpon_ploam_set_state(pp, AIROHA_GPON_O5);
	} else {
		pp->ops->adjust_eqd_o5(pp->priv, eqd);
		pp->eqd = eqd;
	}
}

static void airoha_gpon_ploam_deactivate(struct airoha_gpon_ploam *pp,
                                         u8 onu_id)
{
	if (onu_id != pp->onu_id && onu_id != AIROHA_GPON_PLOAM_ONU_BCAST)
		return;
	if (pp->state != AIROHA_GPON_O4 && pp->state != AIROHA_GPON_O5 &&
	    pp->state != AIROHA_GPON_O6)
		return;

	pp->ops->deactivate(pp->priv);
}

static void airoha_gpon_ploam_disable_sn(struct airoha_gpon_ploam *pp,
                                         const u8 c[AIROHA_GPON_PLOAM_CONTENT_LEN])
{
	u8 mode = c[0];
	bool match = !memcmp(&c[1], pp->sn, sizeof(pp->sn));

	if (pp->state == AIROHA_GPON_O7) {
		if (mode == AIROHA_GPON_DISABLE_PARTICIPATE_ALL ||
		    (mode == AIROHA_GPON_DISABLE_PARTICIPATE && match)) {
			pp->emergency_state = false;
			/* Restart activation from O2 without the stopped session. */
			airoha_gpon_ploam_reset(pp);
			airoha_gpon_ploam_start(pp);
		}
	} else if (pp->state != AIROHA_GPON_O1) {
		if (mode == AIROHA_GPON_DISABLE_DENIED_ALL ||
		    (mode == AIROHA_GPON_DISABLE_DENIED && match)) {
			pp->emergency_state = true;
			airoha_gpon_ploam_set_state(pp, AIROHA_GPON_O7);
		}
	}
}

static void airoha_gpon_ploam_encrypted_port_id(struct airoha_gpon_ploam *pp,
                                                u8 onu_id, u8 type,
                                                const u8 c[AIROHA_GPON_PLOAM_CONTENT_LEN])
{
	u16 port_id = ((u16)c[1] << 4) | (c[2] >> 4);

	if (onu_id != pp->onu_id)
		return;

	pp->ops->set_gem_encryption(pp->priv, port_id, c[0] & 3);
	airoha_gpon_ploam_send_ack(pp, onu_id, type, c);
}

static void airoha_gpon_ploam_assign_alloc_id(struct airoha_gpon_ploam *pp,
                                              u8 onu_id, u8 type,
                                              const u8 c[AIROHA_GPON_PLOAM_CONTENT_LEN])
{
	u16 alloc_id = ((u16)c[0] << 4) | (c[1] >> 4);

	if (onu_id != pp->onu_id)
		return;
	/* c[2]: 0x01 allocates; 0xff deallocates. The default Alloc-ID is implicit. */
	if (pp->state == AIROHA_GPON_O5 && alloc_id != pp->onu_id)
		pp->ops->set_alloc_id(pp->priv, alloc_id, c[2] == 0x01);
	airoha_gpon_ploam_send_ack(pp, onu_id, type, c);
}

static void airoha_gpon_ploam_popup(struct airoha_gpon_ploam *pp, u8 onu_id)
{
	if (onu_id != pp->onu_id && onu_id != AIROHA_GPON_PLOAM_ONU_BCAST)
		return;
	if (pp->state != AIROHA_GPON_O6)
		return;

	airoha_gpon_ploam_set_state(pp, onu_id == AIROHA_GPON_PLOAM_ONU_BCAST ?
	                                        AIROHA_GPON_O4 :
	                                        AIROHA_GPON_O5);
}

static void airoha_gpon_ploam_request_key(struct airoha_gpon_ploam *pp,
                                          u8 onu_id)
{
	if (onu_id != pp->onu_id || pp->state != AIROHA_GPON_O5)
		return;

	pp->ops->request_new_key(pp->priv, pp->aes_key);
	/*
	 * Announce the key under the index the OLT still uses, then flip;
	 * flipping first names a key the OLT has not received.
	 */
	airoha_gpon_ploam_send_encrypt_key(pp);
	pp->key_idx ^= 1;
}

static void airoha_gpon_ploam_configure_port_id(struct airoha_gpon_ploam *pp,
                                                u8 onu_id, u8 type,
                                                const u8 c[AIROHA_GPON_PLOAM_CONTENT_LEN])
{
	u16 port_id = ((u16)c[1] << 4) | (c[2] >> 4);

	if (onu_id != pp->onu_id)
		return;
	/*
	 * Acknowledge an OMCC assignment only once the hardware path is ready;
	 * the OLT retries Configure_Port-ID after a transient failure.
	 */
	if (pp->state == AIROHA_GPON_O5 &&
	    pp->ops->set_omci_gem(pp->priv, port_id, c[0] & 1))
		return;
	airoha_gpon_ploam_send_ack(pp, onu_id, type, c);
}

static void airoha_gpon_ploam_ber_interval(struct airoha_gpon_ploam *pp,
                                           u8 onu_id, u8 type,
                                           const u8 c[AIROHA_GPON_PLOAM_CONTENT_LEN])
{
	if (onu_id != pp->onu_id && onu_id != AIROHA_GPON_PLOAM_ONU_BCAST)
		return;
	/* The interval counts 125 us downstream frames. */
	if (pp->state == AIROHA_GPON_O5)
		pp->ops->set_ber_interval(pp->priv,
		                          get_unaligned_be32(&c[0]) >> 3);
	airoha_gpon_ploam_send_ack(pp, onu_id, type, c);
}

static void airoha_gpon_ploam_key_switching_time(struct airoha_gpon_ploam *pp,
                                                 u8 onu_id, u8 type,
                                                 const u8 c[AIROHA_GPON_PLOAM_CONTENT_LEN])
{
	if (onu_id != pp->onu_id)
		return;
	if (pp->state == AIROHA_GPON_O5)
		pp->ops->set_key_switch_time(pp->priv, get_unaligned_be32(&c[0]));
	airoha_gpon_ploam_send_ack(pp, onu_id, type, c);
}

static void airoha_gpon_ploam_extended_burst_len(struct airoha_gpon_ploam *pp,
                                                 u8 onu_id,
                                                 const u8 c[AIROHA_GPON_PLOAM_CONTENT_LEN])
{
	if (onu_id != AIROHA_GPON_PLOAM_ONU_BCAST || pp->state != AIROHA_GPON_O3)
		return;
	/* c[0]=O3/O4 T3 preamble, c[1]=O5 T3 preamble. */
	pp->ops->set_t3_preamble(pp->priv, c[0], c[1]);
}

static void airoha_gpon_ploam_swift_popup(struct airoha_gpon_ploam *pp,
                                          u8 onu_id)
{
	if (onu_id == AIROHA_GPON_PLOAM_ONU_BCAST && pp->state == AIROHA_GPON_O6)
		airoha_gpon_ploam_set_state(pp, AIROHA_GPON_O5);
}

static void airoha_gpon_ploam_ranging_adjustment(struct airoha_gpon_ploam *pp,
                                                 u8 onu_id, u8 type,
                                                 const u8 c[AIROHA_GPON_PLOAM_CONTENT_LEN])
{
	u32 offset;

	if (onu_id != pp->onu_id && onu_id != AIROHA_GPON_PLOAM_ONU_BCAST)
		return;
	if (pp->state == AIROHA_GPON_O5) {
		/* c[0] bit 1 selects a decrease; c[1..4] is the EqD offset. */
		offset = get_unaligned_be32(&c[1]);
		if (offset) {
			u32 eqd = (c[0] & 2) ? pp->eqd - offset :
			                       pp->eqd + offset;

			pp->ops->adjust_eqd_o5(pp->priv, eqd);
			pp->eqd = eqd;
		}
	}
	airoha_gpon_ploam_send_ack(pp, onu_id, type, c);
}

struct airoha_gpon_ploam *
airoha_gpon_ploam_alloc(const struct airoha_gpon_ploam_ops *ops, void *priv)
{
	struct airoha_gpon_ploam *pp;

	pp = kzalloc(sizeof(*pp), GFP_KERNEL);
	if (!pp)
		return NULL;

	pp->ops = ops;
	pp->priv = priv;
	pp->state = AIROHA_GPON_O1;
	pp->onu_id = AIROHA_GPON_PLOAM_ONU_UNASSIGNED;
	return pp;
}

void airoha_gpon_ploam_free(struct airoha_gpon_ploam *pp)
{
	kfree_sensitive(pp);
}

void airoha_gpon_ploam_set_identity(struct airoha_gpon_ploam *pp,
                                    const u8 sn[8], const u8 passwd[10])
{
	memcpy(pp->sn, sn, sizeof(pp->sn));
	memcpy(pp->passwd, passwd, sizeof(pp->passwd));
}

void airoha_gpon_ploam_reset(struct airoha_gpon_ploam *pp)
{
	pp->state = AIROHA_GPON_O1;
	pp->onu_id = AIROHA_GPON_PLOAM_ONU_UNASSIGNED;
	pp->rei_seq = 0;
	pp->eqd = 0;
	pp->dedup_prev_valid = false;
	pp->dedup_same_cnt = 0;
}

void airoha_gpon_ploam_start(struct airoha_gpon_ploam *pp)
{
	if (pp->state != AIROHA_GPON_O1)
		return;

	/*
	 * A restarted session must not release an ONU that the OLT disabled:
	 * O7 is where Disable_Serial_Number can enable it again.
	 */
	airoha_gpon_ploam_set_state(pp, pp->emergency_state ? AIROHA_GPON_O7 :
	                                                      AIROHA_GPON_O2);
}

void airoha_gpon_ploam_receive(struct airoha_gpon_ploam *pp,
                               const struct airoha_gpon_ploam_msg *msg)
{
	u8 content[AIROHA_GPON_PLOAM_CONTENT_LEN];
	u8 onu_id, type;

	airoha_gpon_ploam_unpack(msg, &onu_id, &type, content);
	if (onu_id != AIROHA_GPON_PLOAM_ONU_BCAST && onu_id != pp->onu_id)
		return;
	if (airoha_gpon_ploam_suppress(pp, msg, type))
		return;

	switch (type) {
	case AIROHA_GPON_PLOAMD_UPSTREAM_OVERHEAD:
		airoha_gpon_ploam_upstream_overhead(pp, onu_id, content);
		break;
	case AIROHA_GPON_PLOAMD_ASSIGN_ONU_ID:
		airoha_gpon_ploam_assign_onu_id(pp, onu_id, content);
		break;
	case AIROHA_GPON_PLOAMD_RANGING_TIME:
		airoha_gpon_ploam_ranging_time(pp, content);
		break;
	case AIROHA_GPON_PLOAMD_DEACTIVATE_ONU_ID:
		airoha_gpon_ploam_deactivate(pp, onu_id);
		break;
	case AIROHA_GPON_PLOAMD_DISABLE_SN:
		airoha_gpon_ploam_disable_sn(pp, content);
		break;
	case AIROHA_GPON_PLOAMD_ENCRYPTED_PORT_ID:
		airoha_gpon_ploam_encrypted_port_id(pp, onu_id, type, content);
		break;
	case AIROHA_GPON_PLOAMD_REQUEST_PASSWORD:
		if (onu_id == pp->onu_id && pp->state == AIROHA_GPON_O5)
			airoha_gpon_ploam_send_password(pp);
		break;
	case AIROHA_GPON_PLOAMD_ASSIGN_ALLOC_ID:
		airoha_gpon_ploam_assign_alloc_id(pp, onu_id, type, content);
		break;
	case AIROHA_GPON_PLOAMD_POPUP:
		airoha_gpon_ploam_popup(pp, onu_id);
		break;
	case AIROHA_GPON_PLOAMD_REQUEST_KEY:
		airoha_gpon_ploam_request_key(pp, onu_id);
		break;
	case AIROHA_GPON_PLOAMD_CONFIGURE_PORT_ID:
		airoha_gpon_ploam_configure_port_id(pp, onu_id, type, content);
		break;
	case AIROHA_GPON_PLOAMD_BER_INTERVAL:
		airoha_gpon_ploam_ber_interval(pp, onu_id, type, content);
		break;
	case AIROHA_GPON_PLOAMD_KEY_SWITCHING_TIME:
		airoha_gpon_ploam_key_switching_time(pp, onu_id, type, content);
		break;
	case AIROHA_GPON_PLOAMD_EXTENDED_BURST_LEN:
		airoha_gpon_ploam_extended_burst_len(pp, onu_id, content);
		break;
	case AIROHA_GPON_PLOAMD_SWIFT_POPUP:
		airoha_gpon_ploam_swift_popup(pp, onu_id);
		break;
	case AIROHA_GPON_PLOAMD_RANGING_ADJUSTMENT:
		airoha_gpon_ploam_ranging_adjustment(pp, onu_id, type, content);
		break;
	default:
		/* PEE, PST, Change_Power_Level, PON-ID and Sleep_Allow are ignored. */
		break;
	}
}

void airoha_gpon_ploam_notify_ber(struct airoha_gpon_ploam *pp, u32 bip_count)
{
	if (pp->state == AIROHA_GPON_O5)
		airoha_gpon_ploam_send_rei(pp, bip_count);
}

void airoha_gpon_ploam_notify_los(struct airoha_gpon_ploam *pp)
{
	/* LOS in O5 enters O6; TO2 resets the line without a Popup in 100 ms. */
	if (pp->state == AIROHA_GPON_O5)
		airoha_gpon_ploam_set_state(pp, AIROHA_GPON_O6);
}

enum airoha_gpon_state
airoha_gpon_ploam_state(const struct airoha_gpon_ploam *pp)
{
	return pp->state;
}

u8 airoha_gpon_ploam_onu_id(const struct airoha_gpon_ploam *pp)
{
	return pp->onu_id;
}

u32 airoha_gpon_ploam_eqd(const struct airoha_gpon_ploam *pp)
{
	return pp->eqd;
}
