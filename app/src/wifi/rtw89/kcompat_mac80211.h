/* nbt_wifi: the network side of kcompat.h: lists, a small sk_buff, and of mac80211 / cfg80211 the types rtw89's
 * compiled files use (the members those files read, named as in Linux 7.4) and its calls (rtw89_glue.c: the ones an
 * access point reaches; the others are never called). Values marked (mem) are include/linux/ieee80211*.h's as
 * remembered, not checked against the header (none is on this PC): they only reach mac80211 (faked here), radiotap
 * (monitor mode, never used) or HE/EHT stations (nbt_wifi's beacon is HT).
 * SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause (as rtw88)
 * Copyright (C) 2026 ghreyy59
 */
#ifndef NBT_RTW89_KCOMPAT_MAC80211_H
#define NBT_RTW89_KCOMPAT_MAC80211_H

/* ---- linux/list.h ---- */
#define LIST_HEAD_INIT(n) { &(n), &(n) }
#define LIST_HEAD(n) struct list_head n = LIST_HEAD_INIT(n)
static __inline void __list_add(struct list_head* n, struct list_head* prev, struct list_head* next)
{
    next->prev = n;
    n->next = next;
    n->prev = prev;
    prev->next = n;
}
#define list_add(n, h) __list_add(n, h, (h)->next)
#define list_add_tail(n, h) __list_add(n, (h)->prev, h)
static __inline void list_del(struct list_head* e)
{
    e->prev->next = e->next;
    e->next->prev = e->prev;
}
#define list_del_init(e) (list_del(e), INIT_LIST_HEAD(e))
#define list_move_tail(e, h) (list_del(e), list_add_tail(e, h))
static __inline void list_splice_tail(struct list_head* l, struct list_head* h)
{
    if (l->next != l) {
        struct list_head *first = l->next, *last = l->prev, *at = h->prev;
        first->prev = at;
        at->next = first;
        last->next = h;
        h->prev = last;
    }
}
#define list_for_each_safe(pos, n, head) for (pos = (head)->next, n = pos->next; pos != (head); pos = n, n = pos->next)
#define list_last_entry(h, t, m) list_entry((h)->prev, t, m)
static __inline size_t list_count_nodes(struct list_head* h) { size_t n = 0; struct list_head* p; for (p = h->next; p != h; p = p->next) ++n; return n; }
#define list_for_each_entry_rcu(pos, head, m, ...) list_for_each_entry(pos, head, m)
#define list_add_tail_rcu(n, h) list_add_tail(n, h)
#define list_del_rcu(e) list_del(e)
#define list_empty(h) ((h)->next == (h))
#define list_entry(p, t, m) container_of(p, t, m)
#define list_first_entry(h, t, m) list_entry((h)->next, t, m)
#define list_first_entry_or_null(h, t, m) (list_empty(h) ? 0 : list_first_entry(h, t, m))
#define list_for_each_entry(pos, head, m)                                                                             \
    for (pos = list_entry((head)->next, __typeof__(*pos), m); &pos->m != (head);                                    \
         pos = list_entry(pos->m.next, __typeof__(*pos), m))
#define list_for_each_entry_safe(pos, n, head, m)                                                                     \
    for (pos = list_entry((head)->next, __typeof__(*pos), m), n = list_entry(pos->m.next, __typeof__(*pos), m);     \
         &pos->m != (head); pos = n, n = list_entry(n->m.next, __typeof__(*n), m))

/* ---- linux/skbuff.h: one buffer, no fragments ---- */
struct sk_buff {
    struct sk_buff *next, *prev;
    u8 *head, *data;
    unsigned len, tail, end;   /* tail, end: offsets from head */
    u8 cb[48];
    u16 protocol, queue_mapping;
    u32 priority;
};
struct sk_buff_head {
    struct sk_buff *next, *prev;
    u32 qlen;
    spinlock_t lock;
};
static __inline struct sk_buff* dev_alloc_skb(unsigned n)
{
    struct sk_buff* s = (struct sk_buff*)calloc(1, sizeof(*s));
    if (s && !(s->head = (u8*)calloc(1, n ? n : 1))) {
        free(s);
        return 0;
    }
    if (s) {
        s->data = s->head;
        s->end = n;
    }
    return s;
}
#define alloc_skb(n, f) dev_alloc_skb(n)
static __inline void kfree_skb(struct sk_buff* s)
{
    if (s)
        free(s->head);
    free(s);
}
#define dev_kfree_skb(s) kfree_skb(s)
#define dev_kfree_skb_any(s) kfree_skb(s)
#define dev_kfree_skb_irq(s) kfree_skb(s)
#define skb_headroom(s) ((unsigned)((s)->data - (s)->head))
#define skb_tail_pointer(s) ((s)->head + (s)->tail)
static __inline void skb_reserve(struct sk_buff* s, unsigned n)
{
    s->data += n;
    s->tail += n;
}
static __inline void* skb_put(struct sk_buff* s, unsigned n)
{
    void* p = s->head + s->tail;
    s->tail += n;
    s->len += n;
    return p;
}
static __inline void* skb_put_zero(struct sk_buff* s, unsigned n) { return memset(skb_put(s, n), 0, n); }
static __inline void* skb_put_data(struct sk_buff* s, const void* d, unsigned n) { return memcpy(skb_put(s, n), d, n); }
static __inline void* skb_push(struct sk_buff* s, unsigned n)
{
    s->data -= n;
    s->len += n;
    return s->data;
}
static __inline u8* skb_pull(struct sk_buff* s, unsigned n)
{
    s->data += n;
    s->len -= n;
    return s->data;
}
static __inline struct sk_buff* skb_copy(const struct sk_buff* s, gfp_t f)
{
    struct sk_buff* c = dev_alloc_skb(s->end);
    (void)f;
    if (c) {
        memcpy(c->head, s->head, s->end);
        c->data = c->head + (s->data - s->head);
        c->len = s->len;
        c->tail = s->tail;
        memcpy(c->cb, s->cb, sizeof(c->cb));
    }
    return c;
}
static __inline void skb_queue_head_init(struct sk_buff_head* q)
{
    q->next = q->prev = (struct sk_buff*)q;
    q->qlen = 0;
}
static __inline void skb_queue_tail(struct sk_buff_head* q, struct sk_buff* s)
{
    s->next = (struct sk_buff*)q;
    s->prev = q->prev;
    q->prev->next = s;
    q->prev = s;
    ++q->qlen;
}
static __inline void skb_unlink(struct sk_buff* s, struct sk_buff_head* q)
{
    s->prev->next = s->next;
    s->next->prev = s->prev;
    --q->qlen;
}
static __inline struct sk_buff* skb_dequeue(struct sk_buff_head* q)
{
    struct sk_buff* s = q->qlen ? q->next : 0;
    if (s)
        skb_unlink(s, q);
    return s;
}
#define skb_queue_empty(q) ((q)->qlen == 0)
#define __skb_queue_tail(q, s) skb_queue_tail(q, s)
#define __skb_unlink(s, q) skb_unlink(s, q)
#define skb_peek(q) ((q)->qlen ? (q)->next : 0)
#define skb_reset_tail_pointer(s) ((s)->tail = (unsigned)((s)->data - (s)->head))
#define skb_queue_len(q) ((q)->qlen)
#define skb_queue_walk_safe(q, s, t)                                                                                  \
    for (s = (q)->next, t = s->next; s != (struct sk_buff*)(q); s = t, t = s->next)
#define __skb_queue_head_init(q) skb_queue_head_init(q)
#define skb_queue_walk(q, s) for (s = (q)->next; s != (struct sk_buff*)(q); s = s->next)
#define skb_tailroom(s) ((s)->end - (s)->tail)
#define skb_reset_mac_header(s) ((void)0)
static __inline void skb_trim(struct sk_buff* s, unsigned n)
{
    if (s->len > n) {
        s->len = n;
        s->tail = (unsigned)(s->data - s->head) + n;
    }
}
static __inline void skb_queue_head(struct sk_buff_head* q, struct sk_buff* s)
{
    s->prev = (struct sk_buff*)q;
    s->next = q->next;
    q->next->prev = s;
    q->next = s;
    ++q->qlen;
}
/* the whole of l before (splice) or after (splice_tail) h's frames */
static __inline void skb_queue_splice(struct sk_buff_head* l, struct sk_buff_head* h)
{
    if (l->qlen) {
        struct sk_buff *first = l->next, *last = l->prev, *next = h->next;
        first->prev = (struct sk_buff*)h;
        h->next = first;
        last->next = next;
        next->prev = last;
        h->qlen += l->qlen;
    }
}
#define skb_queue_splice_init(l, h) (skb_queue_splice(l, h), skb_queue_head_init(l))
static __inline void skb_queue_splice_tail_init(struct sk_buff_head* l, struct sk_buff_head* h)
{
    struct sk_buff* s;
    while ((s = skb_dequeue(l)) != 0)
        skb_queue_tail(h, s);
}
/* more head room (rtw89's tx of a frame with too little): a new buffer */
static __inline int pskb_expand_head(struct sk_buff* s, int nhead, int ntail, gfp_t f)
{
    const unsigned room = (unsigned)(s->data - s->head) + (unsigned)nhead;
    u8* h = (u8*)calloc(1, s->end + (unsigned)nhead + (unsigned)ntail);
    (void)f;
    if (!h)
        return -ENOMEM;
    memcpy(h + nhead, s->head, s->end);
    free(s->head);
    s->head = h;
    s->data = h + room;
    s->tail += (unsigned)nhead;
    s->end += (unsigned)(nhead + ntail);
    return 0;
}
#define NET_SKB_PAD 32
static __inline void skb_queue_purge(struct sk_buff_head* q)
{
    struct sk_buff* s;
    while ((s = skb_dequeue(q)) != 0)
        kfree_skb(s);
}

/* ---- linux/etherdevice.h ---- */
#define ETH_ALEN 6
#define ETH_P_PAE 0x888e
#define ether_addr_copy(d, s) memcpy(d, s, ETH_ALEN)
#define ether_addr_equal(a, b) (!memcmp(a, b, ETH_ALEN))
#define eth_zero_addr(a) memset(a, 0, ETH_ALEN)
#define eth_broadcast_addr(a) memset(a, 0xff, ETH_ALEN)
#define is_multicast_ether_addr(a) (((const u8*)(a))[0] & 1)
static __inline bool is_broadcast_ether_addr(const u8* a) { return (a[0] & a[1] & a[2] & a[3] & a[4] & a[5]) == 0xff; }
static __inline bool is_zero_ether_addr(const u8* a) { return !(a[0] | a[1] | a[2] | a[3] | a[4] | a[5]); }
#define is_valid_ether_addr(a) (!is_multicast_ether_addr(a) && !is_zero_ether_addr(a))
void eth_random_addr(u8* a);

/* ---- odds and ends ---- */
#define U8_MAX 0xff
#define S8_MAX 127
#define S8_MIN (-128)
#define S16_MAX 32767
#define S16_MIN (-32768)
#define U16_MAX 0xffff
#define U32_MAX 0xffffffffu
#define ENOTSUPP 524
#define min3(a, b, c) min(min(a, b), c)
#define max3(a, b, c) max(max(a, b), c)
#define bcd2bin(x) (((u8)(x) & 15) + ((u8)(x) >> 4) * 10)   /* lib/bcd.c: of the low byte (phy.c passes val >> 8 * i) */
#define __le16_to_cpu(x) ((u16)(x))
#define le64_get_bits(v, m) ((u64)FIELD_GET(m, v))
enum led_brightness { LED_OFF = 0, LED_ON = 1, LED_FULL = 255 };
#define wake_up(q) ((void)0)
/* the waits for a firmware report: BT coexistence's queries and leaving LPS (a station's), not an access point's */
#define wait_event_timeout(q, cond, t) ((cond) ? 1 : 0)
/* rtw89's waits for a firmware answer: rtw89_glue.c reads the stick meanwhile (the answer comes in a received frame) */
unsigned long rtw89_wait_done(struct completion* c, unsigned long timeout_ms);
#define wait_for_completion_timeout(c, t) rtw89_wait_done(c, t)

/* ---- mac80211 / cfg80211 / linux/ieee80211.h, as Linux 7.4 names them ---- */
#define IEEE80211_NUM_ACS 4
#define IEEE80211_NUM_TIDS 16
#define IEEE80211_MAX_SSID_LEN 32
#define IEEE80211_MAX_DATA_LEN 2304
#define IEEE80211_HT_MCS_MASK_LEN 10
#define IEEE80211_MLD_MAX_NUM_LINKS 15
#define IEEE80211_LINK_UNSPECIFIED 0xf
#define IEEE80211_MAX_CHAINS 4
#define IEEE80211_TX_MAX_RATES 4
#define IEEE80211_HE_PPE_THRES_MAX_LEN 25
#define IEEE80211_EHT_PPE_THRES_MAX_LEN 32
#define ETHTOOL_FWVERS_LEN 32
#define NL80211_MAX_SUPP_RATES 32
#define IEEE80211_IFACE_ITER_NORMAL 0
#define IEEE80211_IFACE_ITER_ACTIVE 2
/* include/uapi/linux/nl80211.h (WSL's /usr/include/linux/nl80211.h: exact) */
enum nl80211_band { NL80211_BAND_2GHZ, NL80211_BAND_5GHZ, NL80211_BAND_60GHZ, NL80211_BAND_6GHZ, NL80211_BAND_S1GHZ,
                    NL80211_BAND_LC, NUM_NL80211_BANDS };
#define NL80211_BANDS NUM_NL80211_BANDS
enum nl80211_chan_width { NL80211_CHAN_WIDTH_20_NOHT, NL80211_CHAN_WIDTH_20, NL80211_CHAN_WIDTH_40, NL80211_CHAN_WIDTH_80,
                          NL80211_CHAN_WIDTH_80P80, NL80211_CHAN_WIDTH_160, NL80211_CHAN_WIDTH_5, NL80211_CHAN_WIDTH_10,
                          NL80211_CHAN_WIDTH_1, NL80211_CHAN_WIDTH_2, NL80211_CHAN_WIDTH_4, NL80211_CHAN_WIDTH_8,
                          NL80211_CHAN_WIDTH_16, NL80211_CHAN_WIDTH_320 };
enum nl80211_channel_type { NL80211_CHAN_NO_HT, NL80211_CHAN_HT20, NL80211_CHAN_HT40MINUS, NL80211_CHAN_HT40PLUS };
enum nl80211_iftype { NL80211_IFTYPE_UNSPECIFIED, NL80211_IFTYPE_ADHOC, NL80211_IFTYPE_STATION, NL80211_IFTYPE_AP,
                      NL80211_IFTYPE_AP_VLAN, NL80211_IFTYPE_WDS, NL80211_IFTYPE_MONITOR, NL80211_IFTYPE_MESH_POINT,
                      NL80211_IFTYPE_P2P_CLIENT, NL80211_IFTYPE_P2P_GO, NL80211_IFTYPE_P2P_DEVICE, NL80211_IFTYPE_OCB,
                      NL80211_IFTYPE_NAN, NUM_NL80211_IFTYPES };
enum nl80211_dfs_regions { NL80211_DFS_UNSET, NL80211_DFS_FCC, NL80211_DFS_ETSI, NL80211_DFS_JP };
enum nl80211_cqm_rssi_threshold_event { NL80211_CQM_RSSI_THRESHOLD_EVENT_LOW, NL80211_CQM_RSSI_THRESHOLD_EVENT_HIGH,
                                        NL80211_CQM_RSSI_BEACON_LOSS_EVENT };
enum nl80211_he_gi { NL80211_RATE_INFO_HE_GI_0_8, NL80211_RATE_INFO_HE_GI_1_6, NL80211_RATE_INFO_HE_GI_3_2 };
enum nl80211_eht_gi { NL80211_RATE_INFO_EHT_GI_0_8, NL80211_RATE_INFO_EHT_GI_1_6, NL80211_RATE_INFO_EHT_GI_3_2 };
enum nl80211_he_ru_alloc { NL80211_RATE_INFO_HE_RU_ALLOC_26, NL80211_RATE_INFO_HE_RU_ALLOC_52,
                           NL80211_RATE_INFO_HE_RU_ALLOC_106, NL80211_RATE_INFO_HE_RU_ALLOC_242,
                           NL80211_RATE_INFO_HE_RU_ALLOC_484, NL80211_RATE_INFO_HE_RU_ALLOC_996,
                           NL80211_RATE_INFO_HE_RU_ALLOC_2x996 };
enum nl80211_eht_ru_alloc { NL80211_RATE_INFO_EHT_RU_ALLOC_26 };
enum nl80211_txrate_gi { NL80211_TXRATE_DEFAULT_GI, NL80211_TXRATE_FORCE_SGI, NL80211_TXRATE_FORCE_LGI };
enum nl80211_he_ltf { NL80211_RATE_INFO_HE_1XLTF, NL80211_RATE_INFO_HE_2XLTF, NL80211_RATE_INFO_HE_4XLTF };
enum nl80211_eht_ltf { NL80211_RATE_INFO_EHT_1XLTF, NL80211_RATE_INFO_EHT_2XLTF, NL80211_RATE_INFO_EHT_4XLTF,
                      NL80211_RATE_INFO_EHT_6XLTF, NL80211_RATE_INFO_EHT_8XLTF };
enum nl80211_tid_config { NL80211_TID_CONFIG_ENABLE, NL80211_TID_CONFIG_DISABLE };
enum nl80211_tid_config_attr { __NL80211_TID_CONFIG_ATTR_INVALID, NL80211_TID_CONFIG_ATTR_PAD,
                               NL80211_TID_CONFIG_ATTR_VIF_SUPP, NL80211_TID_CONFIG_ATTR_PEER_SUPP,
                               NL80211_TID_CONFIG_ATTR_OVERRIDE, NL80211_TID_CONFIG_ATTR_TIDS,
                               NL80211_TID_CONFIG_ATTR_NOACK, NL80211_TID_CONFIG_ATTR_RETRY_SHORT,
                               NL80211_TID_CONFIG_ATTR_RETRY_LONG, NL80211_TID_CONFIG_ATTR_AMPDU_CTRL,
                               NL80211_TID_CONFIG_ATTR_RTSCTS_CTRL, NL80211_TID_CONFIG_ATTR_AMSDU_CTRL,
                               NL80211_TID_CONFIG_ATTR_TX_RATE_TYPE, NL80211_TID_CONFIG_ATTR_TX_RATE };
enum nl80211_sar_type { NL80211_SAR_TYPE_POWER, NUM_NL80211_SAR_TYPE };
enum nl80211_reg_initiator { NL80211_REGDOM_SET_BY_CORE, NL80211_REGDOM_SET_BY_USER, NL80211_REGDOM_SET_BY_DRIVER,
                             NL80211_REGDOM_SET_BY_COUNTRY_IE };
enum nl80211_tx_power_setting { NL80211_TX_POWER_AUTOMATIC, NL80211_TX_POWER_LIMITED, NL80211_TX_POWER_FIXED };
#define NL80211_FEATURE_STATIC_SMPS (1 << 24)
#define NL80211_FEATURE_DYNAMIC_SMPS (1 << 25)
#define NL80211_FEATURE_SCAN_RANDOM_MAC_ADDR (1 << 29)
#define NL80211_SCAN_FLAG_RANDOM_ADDR (1 << 3)
#define NL80211_SCAN_FLAG_RANDOM_SN (1 << 11)
#define NL80211_SCAN_FLAG_COLOCATED_6GHZ (1 << 14)
#define NL80211_STA_INFO_TX_BITRATE 8
/* ext features: wiphy_ext_feature_set() below is empty, any distinct numbers do */
enum nl80211_ext_feature_index { NL80211_EXT_FEATURE_SET_SCAN_DWELL = 5, NL80211_EXT_FEATURE_SCAN_RANDOM_SN = 31,
                                 NL80211_EXT_FEATURE_CAN_REPLACE_PTK0 = 33 };
enum rate_info_bw { RATE_INFO_BW_20 = 0, RATE_INFO_BW_5, RATE_INFO_BW_10, RATE_INFO_BW_40, RATE_INFO_BW_80,
                    RATE_INFO_BW_160, RATE_INFO_BW_HE_RU, RATE_INFO_BW_320, RATE_INFO_BW_EHT_RU };
#define RATE_INFO_FLAGS_MCS BIT(0)
#define RATE_INFO_FLAGS_VHT_MCS BIT(1)
#define RATE_INFO_FLAGS_SHORT_GI BIT(2)
#define RATE_INFO_FLAGS_HE_MCS BIT(4)
#define RATE_INFO_FLAGS_EHT_MCS BIT(7)
struct rate_info { u16 flags, legacy; u8 mcs, nss, bw, he_gi, he_dcm, he_ru_alloc, n_bonded_ch, eht_gi, eht_ru_alloc; };
enum ieee80211_ac_numbers { IEEE80211_AC_VO, IEEE80211_AC_VI, IEEE80211_AC_BE, IEEE80211_AC_BK };
enum ieee80211_sta_rx_bandwidth { IEEE80211_STA_RX_BW_20, IEEE80211_STA_RX_BW_40, IEEE80211_STA_RX_BW_80,
                                  IEEE80211_STA_RX_BW_160, IEEE80211_STA_RX_BW_320 };
enum ieee80211_sta_state { IEEE80211_STA_NOTEXIST, IEEE80211_STA_NONE, IEEE80211_STA_AUTH, IEEE80211_STA_ASSOC,
                           IEEE80211_STA_AUTHORIZED };
enum ieee80211_smps_mode { IEEE80211_SMPS_AUTOMATIC, IEEE80211_SMPS_OFF, IEEE80211_SMPS_STATIC, IEEE80211_SMPS_DYNAMIC };
enum ieee80211_roc_type { IEEE80211_ROC_TYPE_NORMAL, IEEE80211_ROC_TYPE_MGMT_TX };
enum ieee80211_chanctx_switch_mode { CHANCTX_SWMODE_REASSIGN_VIF, CHANCTX_SWMODE_SWAP_CONTEXTS };
enum ieee80211_reconfig_type { IEEE80211_RECONFIG_TYPE_RESTART, IEEE80211_RECONFIG_TYPE_SUSPEND };
enum ieee80211_ap_reg_power { IEEE80211_REG_UNSET_AP = -1, IEEE80211_REG_LPI_AP, IEEE80211_REG_SP_AP,
                              IEEE80211_REG_VLP_AP };
enum set_key_cmd { SET_KEY, DISABLE_KEY };
enum ieee80211_ampdu_mlme_action { IEEE80211_AMPDU_RX_START, IEEE80211_AMPDU_RX_STOP, IEEE80211_AMPDU_TX_START,
                                   IEEE80211_AMPDU_TX_STOP_CONT, IEEE80211_AMPDU_TX_STOP_FLUSH,
                                   IEEE80211_AMPDU_TX_STOP_FLUSH_CONT, IEEE80211_AMPDU_TX_OPERATIONAL };
#define IEEE80211_AMPDU_TX_START_IMMEDIATE 1
#define IEEE80211_AMPDU_TX_START_DELAY_ADDBA 2
enum mac80211_rx_encoding { RX_ENC_LEGACY = 0, RX_ENC_HT, RX_ENC_VHT, RX_ENC_HE, RX_ENC_EHT };
enum led_brightness_rtw89_unused { LED_COLOR_ID_WHITE = 0, LED_COLOR_ID_RED, LED_COLOR_ID_GREEN, LED_COLOR_ID_BLUE };

struct ieee80211_channel { enum nl80211_band band; u32 center_freq; u16 freq_offset, hw_value; u32 flags;
                           int max_antenna_gain, max_power, max_reg_power; bool beacon_found; u32 orig_flags;
                           int orig_mag, orig_mpwr; s8 psd; };
#define IEEE80211_CHAN_DISABLED BIT(0)
#define IEEE80211_CHAN_NO_IR BIT(1)
#define IEEE80211_CHAN_RADAR BIT(3)
#define IEEE80211_CHAN_NO_HT40PLUS BIT(4)
#define IEEE80211_CHAN_NO_HT40MINUS BIT(5)
#define IEEE80211_CHAN_NO_OFDM BIT(6)
#define IEEE80211_CHAN_NO_80MHZ BIT(7)
#define IEEE80211_CHAN_NO_160MHZ BIT(8)
#define IEEE80211_CHAN_PSD BIT(20)
struct cfg80211_chan_def { struct ieee80211_channel* chan; enum nl80211_chan_width width; u32 center_freq1, center_freq2;
                           u16 freq1_offset, punctured; };
struct ieee80211_chan_req { struct cfg80211_chan_def oper, ap; };
struct ieee80211_chanctx_conf { struct cfg80211_chan_def def, min_def, ap; int radio_idx; u8 rx_chains_static,
                                rx_chains_dynamic; bool radar_enabled; u8 drv_priv[] __aligned(sizeof(void*)); };
#define IEEE80211_CHANCTX_CHANGE_WIDTH BIT(0)
#define IEEE80211_CHANCTX_CHANGE_RX_CHAINS BIT(1)
#define IEEE80211_CHANCTX_CHANGE_RADAR BIT(2)
#define IEEE80211_CHANCTX_CHANGE_CHANNEL BIT(3)
#define IEEE80211_CHANCTX_CHANGE_MIN_DEF BIT(4)
#define IEEE80211_CHANCTX_CHANGE_AP BIT(5)
#define IEEE80211_CHANCTX_CHANGE_PUNCTURING BIT(6)
struct ieee80211_he_mu_edca_param_ac_rec { u8 aifsn, ecw_min_max, mu_edca_timer; } __packed;
struct ieee80211_tx_queue_params { u16 txop, cw_min, cw_max; u8 aifs; bool acm, uapsd, mu_edca;
                                   struct ieee80211_he_mu_edca_param_ac_rec mu_edca_param_rec; };
struct ieee80211_hdr { __le16 frame_control, duration_id; u8 addr1[ETH_ALEN], addr2[ETH_ALEN], addr3[ETH_ALEN];
                       __le16 seq_ctrl; u8 addr4[ETH_ALEN]; } __packed;
struct ieee80211_hdr_3addr { __le16 frame_control, duration_id; u8 addr1[ETH_ALEN], addr2[ETH_ALEN], addr3[ETH_ALEN];
                             __le16 seq_ctrl; } __packed;
struct ieee80211_qos_hdr { __le16 frame_control, duration_id; u8 addr1[ETH_ALEN], addr2[ETH_ALEN], addr3[ETH_ALEN];
                           __le16 seq_ctrl, qos_ctrl; } __packed;
struct ieee80211_trigger { __le16 frame_control, duration; u8 ra[ETH_ALEN], ta[ETH_ALEN]; __le64 common_info;
                           u8 variable[]; } __packed;
struct ieee80211_mgmt {
    __le16 frame_control, duration;
    u8 da[ETH_ALEN], sa[ETH_ALEN], bssid[ETH_ALEN];
    __le16 seq_ctrl;
    union {
        struct { __le64 timestamp; __le16 beacon_int, capab_info; u8 variable[0]; } __packed beacon, probe_resp;
        struct { __le16 capab_info, listen_interval; u8 variable[0]; } __packed assoc_req;
        struct {
            u8 category;
            union { struct { u8 action; u8 trans_id[2]; } __packed sa_query; } u;
        } __packed action;
    } u;
} __packed;
struct led_classdev { int x; };
struct led_classdev_mc { struct led_classdev led_cdev; unsigned num_colors; struct mc_subled* subled_info; };
struct mc_subled { unsigned color_index, brightness, intensity, channel; };

/* ---- capabilities ---- */
struct ieee80211_mcs_info { u8 rx_mask[IEEE80211_HT_MCS_MASK_LEN]; __le16 rx_highest; u8 tx_params, reserved[3]; } __packed;
struct ieee80211_vht_mcs_info { __le16 rx_mcs_map, rx_highest, tx_mcs_map, tx_highest; } __packed;
struct ieee80211_sta_ht_cap { u16 cap; bool ht_supported; u8 ampdu_factor, ampdu_density; struct ieee80211_mcs_info mcs; };
struct ieee80211_sta_vht_cap { bool vht_supported; u32 cap; struct ieee80211_vht_mcs_info vht_mcs; };
struct ieee80211_he_cap_elem { u8 mac_cap_info[6], phy_cap_info[11]; } __packed;
struct ieee80211_he_mcs_nss_supp { __le16 rx_mcs_80, tx_mcs_80, rx_mcs_160, tx_mcs_160, rx_mcs_80p80, tx_mcs_80p80; } __packed;
struct ieee80211_sta_he_cap { bool has_he; struct ieee80211_he_cap_elem he_cap_elem;
                              struct ieee80211_he_mcs_nss_supp he_mcs_nss_supp; u8 ppe_thres[IEEE80211_HE_PPE_THRES_MAX_LEN]; };
struct ieee80211_he_6ghz_capa { __le16 capa; } __packed;
struct ieee80211_eht_cap_elem_fixed { u8 mac_cap_info[2], phy_cap_info[9]; } __packed;
struct ieee80211_eht_mcs_nss_supp_20mhz_only {
    union { struct { u8 rx_tx_mcs7_max_nss, rx_tx_mcs9_max_nss, rx_tx_mcs11_max_nss, rx_tx_mcs13_max_nss; };
            u8 rx_tx_max_nss[4]; };
} __packed;
struct ieee80211_eht_mcs_nss_supp_bw {
    union { struct { u8 rx_tx_mcs9_max_nss, rx_tx_mcs11_max_nss, rx_tx_mcs13_max_nss; }; u8 rx_tx_max_nss[3]; };
} __packed;
struct ieee80211_eht_mcs_nss_supp {
    union { struct ieee80211_eht_mcs_nss_supp_20mhz_only only_20mhz;
            struct { struct ieee80211_eht_mcs_nss_supp_bw _80, _160, _320; } __packed bw; } __packed;
} __packed;
struct ieee80211_sta_eht_cap { bool has_eht; struct ieee80211_eht_cap_elem_fixed eht_cap_elem;
                               struct ieee80211_eht_mcs_nss_supp eht_mcs_nss_supp;
                               u8 eht_ppe_thres[IEEE80211_EHT_PPE_THRES_MAX_LEN]; };
struct ieee80211_sband_iftype_data { u16 types_mask; struct ieee80211_sta_he_cap he_cap;
                                     struct ieee80211_he_6ghz_capa he_6ghz_capa; struct ieee80211_sta_eht_cap eht_cap;
                                     struct { const u8* data; unsigned len; } vendor_elems; };
struct ieee80211_rate { u32 flags; u16 bitrate, hw_value, hw_value_short; };
#define IEEE80211_RATE_SHORT_PREAMBLE BIT(0)
struct ieee80211_supported_band { struct ieee80211_channel* channels; struct ieee80211_rate* bitrates;
                                  enum nl80211_band band; int n_channels, n_bitrates;
                                  struct ieee80211_sta_ht_cap ht_cap; struct ieee80211_sta_vht_cap vht_cap;
                                  struct { u8 a; } s1g_cap; u16 n_iftype_data;
                                  const struct ieee80211_sband_iftype_data* iftype_data; };
#define _ieee80211_set_sband_iftype_data(sb, d, n) ((sb)->iftype_data = (d), (sb)->n_iftype_data = (u16)(n))
#define ieee80211_set_sband_iftype_data(sb, d) _ieee80211_set_sband_iftype_data(sb, d, ARRAY_SIZE(d))

/* HT, VHT: include/linux/ieee80211-ht.h, -vht.h (as rtw88's, exact) */
#define IEEE80211_HT_CAP_LDPC_CODING 0x0001
#define IEEE80211_HT_CAP_SUP_WIDTH_20_40 0x0002
#define IEEE80211_HT_CAP_SM_PS 0x000c
#define IEEE80211_HT_CAP_SGI_20 0x0020
#define IEEE80211_HT_CAP_SGI_40 0x0040
#define IEEE80211_HT_CAP_TX_STBC 0x0080
#define IEEE80211_HT_CAP_RX_STBC 0x0300
#define IEEE80211_HT_CAP_RX_STBC_SHIFT 8
#define IEEE80211_HT_CAP_MAX_AMSDU 0x0800
#define IEEE80211_HT_CAP_DSSSCCK40 0x1000
#define IEEE80211_HT_MCS_TX_DEFINED 0x01
#define IEEE80211_HT_MAX_AMPDU_64K 3
#define IEEE80211_HT_MPDU_DENSITY_NONE 0
#define IEEE80211_HT_MPDU_DENSITY_2 4
#define IEEE80211_HT_MPDU_DENSITY_16 7
#define IEEE80211_VHT_CAP_MAX_MPDU_LENGTH_3895 0x00000000
#define IEEE80211_VHT_CAP_MAX_MPDU_LENGTH_7991 0x00000001
#define IEEE80211_VHT_CAP_MAX_MPDU_LENGTH_11454 0x00000002
#define IEEE80211_VHT_CAP_SUPP_CHAN_WIDTH_160MHZ 0x00000004
#define IEEE80211_VHT_CAP_RXLDPC 0x00000010
#define IEEE80211_VHT_CAP_SHORT_GI_80 0x00000020
#define IEEE80211_VHT_CAP_SHORT_GI_160 0x00000040
#define IEEE80211_VHT_CAP_TXSTBC 0x00000080
#define IEEE80211_VHT_CAP_RXSTBC_1 0x00000100
#define IEEE80211_VHT_CAP_RXSTBC_MASK 0x00000700
#define IEEE80211_VHT_CAP_SU_BEAMFORMER_CAPABLE 0x00000800
#define IEEE80211_VHT_CAP_SU_BEAMFORMEE_CAPABLE 0x00001000
#define IEEE80211_VHT_CAP_BEAMFORMEE_STS_SHIFT 13
#define IEEE80211_VHT_CAP_BEAMFORMEE_STS_MASK (7 << IEEE80211_VHT_CAP_BEAMFORMEE_STS_SHIFT)
#define IEEE80211_VHT_CAP_SOUNDING_DIMENSIONS_SHIFT 16
#define IEEE80211_VHT_CAP_SOUNDING_DIMENSIONS_MASK (7 << IEEE80211_VHT_CAP_SOUNDING_DIMENSIONS_SHIFT)
#define IEEE80211_VHT_CAP_MU_BEAMFORMER_CAPABLE 0x00080000
#define IEEE80211_VHT_CAP_MU_BEAMFORMEE_CAPABLE 0x00100000
#define IEEE80211_VHT_CAP_HTC_VHT 0x00400000
#define IEEE80211_VHT_CAP_MAX_A_MPDU_LENGTH_EXPONENT_SHIFT 23
#define IEEE80211_VHT_CAP_MAX_A_MPDU_LENGTH_EXPONENT_MASK (7 << 23)
#define IEEE80211_VHT_EXT_NSS_BW_CAPABLE BIT(13)
#define IEEE80211_VHT_MAX_AMPDU_256K 5
#define IEEE80211_VHT_MAX_AMPDU_1024K 7
enum ieee80211_vht_mcs_support { IEEE80211_VHT_MCS_SUPPORT_0_7, IEEE80211_VHT_MCS_SUPPORT_0_8,
                                 IEEE80211_VHT_MCS_SUPPORT_0_9, IEEE80211_VHT_MCS_NOT_SUPPORTED };
/* HE (mem) */
#define IEEE80211_HE_MAC_CAP0_HTC_HE 0x01
#define IEEE80211_HE_MAC_CAP1_TF_MAC_PAD_DUR_16US 0x08
#define IEEE80211_HE_MAC_CAP2_ALL_ACK 0x02
#define IEEE80211_HE_MAC_CAP2_BSR 0x08
#define IEEE80211_HE_MAC_CAP3_OMI_CONTROL 0x02
#define IEEE80211_HE_MAC_CAP3_MAX_AMPDU_LEN_EXP_EXT_2 0x10
#define IEEE80211_HE_MAC_CAP4_OPS 0x08
#define IEEE80211_HE_MAC_CAP4_AMSDU_IN_AMPDU 0x10
#define IEEE80211_HE_MAC_CAP5_HT_VHT_TRIG_FRAME_RX 0x80
#define IEEE80211_HE_PHY_CAP0_CHANNEL_WIDTH_SET_40MHZ_IN_2G 0x02
#define IEEE80211_HE_PHY_CAP0_CHANNEL_WIDTH_SET_40MHZ_80MHZ_IN_5G 0x04
#define IEEE80211_HE_PHY_CAP0_CHANNEL_WIDTH_SET_160MHZ_IN_5G 0x08
#define IEEE80211_HE_PHY_CAP0_CHANNEL_WIDTH_SET_80PLUS80_MHZ_IN_5G 0x10
#define IEEE80211_HE_PHY_CAP0_CHANNEL_WIDTH_SET_MASK_ALL 0xfe
#define IEEE80211_HE_PHY_CAP1_DEVICE_CLASS_A 0x10
#define IEEE80211_HE_PHY_CAP1_LDPC_CODING_IN_PAYLOAD 0x20
#define IEEE80211_HE_PHY_CAP1_HE_LTF_AND_GI_FOR_HE_PPDUS_0_8US 0x40
#define IEEE80211_HE_PHY_CAP2_NDP_4x_LTF_AND_3_2US 0x02
#define IEEE80211_HE_PHY_CAP2_STBC_TX_UNDER_80MHZ 0x04
#define IEEE80211_HE_PHY_CAP2_STBC_RX_UNDER_80MHZ 0x08
#define IEEE80211_HE_PHY_CAP2_DOPPLER_TX 0x10
#define IEEE80211_HE_PHY_CAP3_DCM_MAX_CONST_TX_16_QAM 0x03
#define IEEE80211_HE_PHY_CAP3_DCM_MAX_TX_NSS_2 0x04
#define IEEE80211_HE_PHY_CAP3_DCM_MAX_CONST_RX_16_QAM 0x18
#define IEEE80211_HE_PHY_CAP3_RX_PARTIAL_BW_SU_IN_20MHZ_MU 0x40
#define IEEE80211_HE_PHY_CAP3_SU_BEAMFORMER 0x80
#define IEEE80211_HE_PHY_CAP4_SU_BEAMFORMEE 0x01
#define IEEE80211_HE_PHY_CAP4_MU_BEAMFORMER 0x02
#define IEEE80211_HE_PHY_CAP4_BEAMFORMEE_MAX_STS_UNDER_80MHZ_4 0x0c
#define IEEE80211_HE_PHY_CAP4_BEAMFORMEE_MAX_STS_ABOVE_80MHZ_4 0x60
#define IEEE80211_HE_PHY_CAP5_BEAMFORMEE_NUM_SND_DIM_UNDER_80MHZ_MASK 0x07
#define IEEE80211_HE_PHY_CAP5_NG16_SU_FEEDBACK 0x40
#define IEEE80211_HE_PHY_CAP5_NG16_MU_FEEDBACK 0x80
#define IEEE80211_HE_PHY_CAP6_CODEBOOK_SIZE_42_SU 0x01
#define IEEE80211_HE_PHY_CAP6_CODEBOOK_SIZE_75_MU 0x02
#define IEEE80211_HE_PHY_CAP6_TRIG_SU_BEAMFORMING_FB 0x04
#define IEEE80211_HE_PHY_CAP6_PARTIAL_BW_EXT_RANGE 0x20
#define IEEE80211_HE_PHY_CAP6_PPE_THRESHOLD_PRESENT 0x80
#define IEEE80211_HE_PHY_CAP7_POWER_BOOST_FACTOR_SUPP 0x02
#define IEEE80211_HE_PHY_CAP7_HE_SU_MU_PPDU_4XLTF_AND_08_US_GI 0x04
#define IEEE80211_HE_PHY_CAP7_MAX_NC_1 0x08
#define IEEE80211_HE_PHY_CAP8_HE_ER_SU_PPDU_4XLTF_AND_08_US_GI 0x01
#define IEEE80211_HE_PHY_CAP8_20MHZ_IN_160MHZ_HE_PPDU 0x04
#define IEEE80211_HE_PHY_CAP8_80MHZ_IN_160MHZ_HE_PPDU 0x08
#define IEEE80211_HE_PHY_CAP8_HE_ER_SU_1XLTF_AND_08_US_GI 0x10
#define IEEE80211_HE_PHY_CAP8_DCM_MAX_RU_996 0x80
#define IEEE80211_HE_PHY_CAP9_LONGER_THAN_16_SIGB_OFDM_SYM 0x01
#define IEEE80211_HE_PHY_CAP9_TX_1024_QAM_LESS_THAN_242_TONE_RU 0x04
#define IEEE80211_HE_PHY_CAP9_RX_1024_QAM_LESS_THAN_242_TONE_RU 0x08
#define IEEE80211_HE_PHY_CAP9_RX_FULL_BW_SU_USING_MU_WITH_COMP_SIGB 0x10
#define IEEE80211_HE_PHY_CAP9_RX_FULL_BW_SU_USING_MU_WITH_NON_COMP_SIGB 0x20
#define IEEE80211_HE_PHY_CAP9_NOMINAL_PKT_PADDING_16US 0x80
#define IEEE80211_HE_PHY_CAP9_NOMINAL_PKT_PADDING_MASK 0xc0
enum ieee80211_he_mcs_support { IEEE80211_HE_MCS_SUPPORT_0_7, IEEE80211_HE_MCS_SUPPORT_0_9,
                                IEEE80211_HE_MCS_SUPPORT_0_11, IEEE80211_HE_MCS_NOT_SUPPORTED };
#define IEEE80211_HE_OPERATION_ER_SU_DISABLE 0x00010000
#define IEEE80211_HE_6GHZ_CAP_MIN_MPDU_START 0x0007
#define IEEE80211_HE_6GHZ_CAP_MAX_AMPDU_LEN_EXP 0x0038
#define IEEE80211_HE_6GHZ_CAP_MAX_MPDU_LEN 0x00c0
#define IEEE80211_PPE_THRES_NSS_MASK 0x07
#define IEEE80211_PPE_THRES_RU_INDEX_BITMASK_MASK 0x78
#define IEEE80211_PPE_THRES_INFO_PPET_SIZE 3
/* EHT (mem) */
#define IEEE80211_EHT_MAC_CAP0_MAX_MPDU_LEN_MASK 0xc0
#define IEEE80211_EHT_PHY_CAP0_320MHZ_IN_6GHZ 0x02
#define IEEE80211_EHT_PHY_CAP0_NDP_4_EHT_LFT_32_GI 0x08
#define IEEE80211_EHT_PHY_CAP0_SU_BEAMFORMEE 0x40
#define IEEE80211_EHT_PHY_CAP0_BEAMFORMEE_SS_80MHZ_MASK 0x80
#define IEEE80211_EHT_PHY_CAP1_BEAMFORMEE_SS_80MHZ_MASK 0x03
#define IEEE80211_EHT_PHY_CAP1_BEAMFORMEE_SS_160MHZ_MASK 0x1c
#define IEEE80211_EHT_PHY_CAP1_BEAMFORMEE_SS_320MHZ_MASK 0xe0
#define IEEE80211_EHT_PHY_CAP3_CODEBOOK_4_2_SU_FDBK 0x20
#define IEEE80211_EHT_PHY_CAP3_CODEBOOK_7_5_MU_FDBK 0x40
#define IEEE80211_EHT_PHY_CAP3_TRIG_SU_BF_FDBK 0x80
#define IEEE80211_EHT_PHY_CAP3_TRIG_MU_BF_PART_BW_FDBK 0x01
#define IEEE80211_EHT_PHY_CAP4_POWER_BOOST_FACT_SUPP 0x08
#define IEEE80211_EHT_PHY_CAP4_MAX_NC_MASK 0xf0
#define IEEE80211_EHT_PHY_CAP5_PPE_THRESHOLD_PRESENT 0x08
#define IEEE80211_EHT_PHY_CAP5_COMMON_NOMINAL_PKT_PAD_MASK 0x30
#define IEEE80211_EHT_PHY_CAP5_COMMON_NOMINAL_PKT_PAD_20US 0x30
#define IEEE80211_EHT_PPE_THRES_INFO_HEADER_SIZE 9
#define IEEE80211_EHT_PPE_THRES_INFO_PPET_SIZE 3
#define IEEE80211_EHT_PPE_THRES_RU_INDEX_BITMASK_MASK 0x01f0
#define IEEE80211_EHT_MCS_NSS_RX 0x0f
#define IEEE80211_EHT_MCS_NSS_TX 0xf0
#define IEEE80211_EML_CAP_EML_PADDING_DELAY_256US 4
#define IEEE80211_EML_CAP_EMLSR_TRANSITION_DELAY_256US 5

/* ---- frames: linux/ieee80211.h (exact) ---- */
#define IEEE80211_FCTL_FTYPE 0x000c
#define IEEE80211_FCTL_STYPE 0x00f0
#define IEEE80211_FCTL_TODS 0x0100
#define IEEE80211_FCTL_FROMDS 0x0200
#define IEEE80211_FCTL_MOREFRAGS 0x0400
#define IEEE80211_FCTL_RETRY 0x0800
#define IEEE80211_FCTL_PM 0x1000
#define IEEE80211_FCTL_MOREDATA 0x2000
#define IEEE80211_FCTL_PROTECTED 0x4000
#define IEEE80211_FCTL_ORDER 0x8000
#define IEEE80211_FTYPE_MGMT 0x0000
#define IEEE80211_FTYPE_CTL 0x0004
#define IEEE80211_FTYPE_DATA 0x0008
#define IEEE80211_STYPE_ASSOC_REQ 0x0000
#define IEEE80211_STYPE_REASSOC_REQ 0x0020
#define IEEE80211_STYPE_PROBE_RESP 0x0050
#define IEEE80211_STYPE_BEACON 0x0080
#define IEEE80211_STYPE_ACTION 0x00d0
#define IEEE80211_STYPE_TRIGGER 0x0020
#define IEEE80211_STYPE_PSPOLL 0x00a0
#define IEEE80211_STYPE_DATA 0x0000
#define IEEE80211_STYPE_NULLFUNC 0x0040
#define IEEE80211_STYPE_QOS_DATA 0x0080
#define IEEE80211_STYPE_QOS_NULLFUNC 0x00c0
#define IEEE80211_SCTL_FRAG 0x000f
#define IEEE80211_SCTL_SEQ 0xfff0
#define IEEE80211_SN_MASK (IEEE80211_SCTL_SEQ >> 4)
#define IEEE80211_SN_MODULO (IEEE80211_SN_MASK + 1)
#define IEEE80211_QOS_CTL_LEN 2
#define IEEE80211_QOS_CTL_TAG1D_MASK 0x0007
#define IEEE80211_QOS_CTL_TID_MASK 0x000f
#define IEEE80211_QOS_CTL_EOSP 0x0010
#define IEEE80211_HT_CTL_LEN 4
#define IEEE80211_WMM_IE_STA_QOSINFO_SP_ALL 0x00
#define IEEE80211_TRIGGER_TYPE_MASK 0xf
#define IEEE80211_TRIGGER_TYPE_BASIC 0x0
#define IEEE80211_TRIGGER_TYPE_MU_BAR 0x2
#define IEEE80211_TRIGGER_ULBW_MASK 0xc0000
#define IEEE80211_TRIGGER_ULBW_160_80P80MHZ 0xc0000
#define IEEE80211_MAX_MPDU_LEN_VHT_11454 11454
#define IEEE80211_P2P_ATTR_ABSENCE_NOTICE 12
#define IEEE80211_P2P_OPPPS_ENABLE_BIT BIT(7)
#define IEEE80211_P2P_OPPPS_CTWINDOW_MASK 0x7f
#define IEEE80211_TPE_CAT_6GHZ_DEFAULT 0
#define WLAN_OUI_WFA 0x506f9a
#define WLAN_OUI_TYPE_WFA_P2P 9
#define WLAN_EID_SSID 0
#define WLAN_EID_SUPP_RATES 1
#define WLAN_EID_DS_PARAMS 3
#define WLAN_EID_TIM 5
#define WLAN_EID_EXT_CAPABILITY 127
#define WLAN_EID_VENDOR_SPECIFIC 221
#define WLAN_EXT_CAPA1_EXT_CHANNEL_SWITCHING BIT(2)
#define WLAN_EXT_CAPA3_MULTI_BSSID_SUPPORT BIT(6)
#define WLAN_EXT_CAPA8_OPMODE_NOTIF BIT(6)
#define WLAN_EXT_CAPA10_OBSS_NARROW_BW_RU_TOLERANCE_SUPPORT BIT(7)
#define WLAN_CATEGORY_SA_QUERY 8
#define WLAN_ACTION_SA_QUERY_RESPONSE 1
enum ieee80211_key_len { WLAN_KEY_LEN_WEP40 = 5, WLAN_KEY_LEN_WEP104 = 13, WLAN_KEY_LEN_CCMP = 16,
                         WLAN_KEY_LEN_CCMP_256 = 32, WLAN_KEY_LEN_TKIP = 32, WLAN_KEY_LEN_AES_CMAC = 16,
                         WLAN_KEY_LEN_SMS4 = 32, WLAN_KEY_LEN_GCMP = 16, WLAN_KEY_LEN_GCMP_256 = 32,
                         WLAN_KEY_LEN_BIP_CMAC_256 = 32, WLAN_KEY_LEN_BIP_GMAC_128 = 16, WLAN_KEY_LEN_BIP_GMAC_256 = 32 };
static const u8 rfc1042_header[6] __attribute__((unused)) = {0xaa, 0xaa, 0x03, 0x00, 0x00, 0x00};
struct arphdr { __be16 ar_hrd, ar_pro; u8 ar_hln, ar_pln; __be16 ar_op; };
#define ARPHRD_ETHER 1
#define ARPOP_REQUEST 1
#define ARPOP_REPLY 2
#define WLAN_CIPHER_SUITE_WEP40 0x000fac01
#define WLAN_CIPHER_SUITE_TKIP 0x000fac02
#define WLAN_CIPHER_SUITE_CCMP 0x000fac04
#define WLAN_CIPHER_SUITE_WEP104 0x000fac05
#define WLAN_CIPHER_SUITE_AES_CMAC 0x000fac06
#define WLAN_CIPHER_SUITE_GCMP 0x000fac08
#define WLAN_CIPHER_SUITE_GCMP_256 0x000fac09
#define WLAN_CIPHER_SUITE_CCMP_256 0x000fac0a
#define WLAN_CIPHER_SUITE_BIP_GMAC_128 0x000fac0b
#define WLAN_CIPHER_SUITE_BIP_GMAC_256 0x000fac0c
#define WLAN_CIPHER_SUITE_BIP_CMAC_256 0x000fac0d
static __inline bool ieee80211_has_tods(__le16 fc) { return (fc & IEEE80211_FCTL_TODS) != 0; }
static __inline bool ieee80211_has_fromds(__le16 fc) { return (fc & IEEE80211_FCTL_FROMDS) != 0; }
static __inline bool ieee80211_has_a4(__le16 fc) { return (fc & (IEEE80211_FCTL_TODS | IEEE80211_FCTL_FROMDS)) ==
                                                         (IEEE80211_FCTL_TODS | IEEE80211_FCTL_FROMDS); }
#define ieee80211_has_pm(fc) (((fc) & IEEE80211_FCTL_PM) != 0)
#define ieee80211_has_protected(fc) (((fc) & IEEE80211_FCTL_PROTECTED) != 0)
#define rtw89_fc_is(fc, t) (((fc) & (IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE)) == (t))
#define ieee80211_is_mgmt(fc) (((fc) & IEEE80211_FCTL_FTYPE) == IEEE80211_FTYPE_MGMT)
#define ieee80211_is_ctl(fc) (((fc) & IEEE80211_FCTL_FTYPE) == IEEE80211_FTYPE_CTL)
#define ieee80211_is_data(fc) (((fc) & IEEE80211_FCTL_FTYPE) == IEEE80211_FTYPE_DATA)
#define ieee80211_is_data_qos(fc) (((fc) & (IEEE80211_FCTL_FTYPE | 0x0080)) == (IEEE80211_FTYPE_DATA | 0x0080))
#define ieee80211_is_beacon(fc) rtw89_fc_is(fc, IEEE80211_FTYPE_MGMT | IEEE80211_STYPE_BEACON)
#define ieee80211_is_probe_resp(fc) rtw89_fc_is(fc, IEEE80211_FTYPE_MGMT | IEEE80211_STYPE_PROBE_RESP)
#define ieee80211_is_assoc_req(fc) rtw89_fc_is(fc, IEEE80211_FTYPE_MGMT | IEEE80211_STYPE_ASSOC_REQ)
#define ieee80211_is_action(fc) rtw89_fc_is(fc, IEEE80211_FTYPE_MGMT | IEEE80211_STYPE_ACTION)
#define ieee80211_is_pspoll(fc) rtw89_fc_is(fc, IEEE80211_FTYPE_CTL | IEEE80211_STYPE_PSPOLL)
#define ieee80211_is_trigger(fc) rtw89_fc_is(fc, IEEE80211_FTYPE_CTL | IEEE80211_STYPE_TRIGGER)
#define ieee80211_is_nullfunc(fc) rtw89_fc_is(fc, IEEE80211_FTYPE_DATA | IEEE80211_STYPE_NULLFUNC)
#define ieee80211_is_qos_nullfunc(fc) rtw89_fc_is(fc, IEEE80211_FTYPE_DATA | IEEE80211_STYPE_QOS_NULLFUNC)
#define ieee80211_is_any_nullfunc(fc) (ieee80211_is_nullfunc(fc) || ieee80211_is_qos_nullfunc(fc))
static __inline unsigned ieee80211_hdrlen(__le16 fc)
{
    unsigned n = 24;
    if (ieee80211_is_ctl(fc))
        return 16;   /* the control frames rtw89 asks about (PS-Poll, trigger) */
    if (ieee80211_is_data(fc)) {
        if (ieee80211_has_a4(fc))
            n = 30;
        if (ieee80211_is_data_qos(fc)) {
            n += IEEE80211_QOS_CTL_LEN;
            if (fc & IEEE80211_FCTL_ORDER)
                n += IEEE80211_HT_CTL_LEN;
        }
        return n;
    }
    if (ieee80211_is_mgmt(fc) && (fc & IEEE80211_FCTL_ORDER))
        n += IEEE80211_HT_CTL_LEN;
    return n;
}
static __inline u8* ieee80211_get_qos_ctl(struct ieee80211_hdr* h)
{
    return ieee80211_has_a4(h->frame_control) ? (u8*)h + 30 : (u8*)h + 24;
}
#define ieee80211_get_tid(h) ((u8)(ieee80211_get_qos_ctl(h)[0] & IEEE80211_QOS_CTL_TID_MASK))
#define ieee80211_get_sn(h) ((u16)((h)->seq_ctrl >> 4))
#define ieee80211_sn_less(a, b) ((((a) - (b)) & IEEE80211_SN_MASK) > (IEEE80211_SN_MODULO >> 1))
#define ieee80211_tu_to_usec(tu) ((u64)(tu) * 1024)
struct element { u8 id, datalen; u8 data[]; } __packed;
static __inline const struct element* cfg80211_find_elem(u8 id, const u8* ies, unsigned len)
{
    unsigned at;
    for (at = 0; at + 2 <= len && at + 2u + ies[at + 1] <= len; at += 2u + ies[at + 1])
        if (ies[at] == id)
            return (const struct element*)(ies + at);
    return 0;
}

/* ---- regulatory, wiphy, hw ---- */
struct ieee80211_iface_limit { u16 max, types; };
struct ieee80211_iface_combination { const struct ieee80211_iface_limit* limits; u32 num_different_channels;
                                     u16 max_interfaces; u8 n_limits; bool beacon_int_infra_match;
                                     u8 radar_detect_widths, radar_detect_regions; u32 beacon_int_min_gcd; };
struct cfg80211_sar_freq_ranges { u32 start_freq, end_freq; };
struct cfg80211_sar_capa { enum nl80211_sar_type type; u32 num_freq_ranges;
                           const struct cfg80211_sar_freq_ranges* freq_ranges; };
struct cfg80211_sar_sub_specs { s32 power; u32 freq_range_index; };
struct cfg80211_sar_specs { enum nl80211_sar_type type; u32 num_sub_specs; struct cfg80211_sar_sub_specs sub_specs[]; };
struct regulatory_request { enum nl80211_reg_initiator initiator; char alpha2[3]; enum nl80211_dfs_regions dfs_region; };
#define REGULATORY_CUSTOM_REG BIT(0)
#define REGULATORY_STRICT_REG BIT(1)
#define REGULATORY_DISABLE_BEACON_HINTS BIT(2)
#define REGULATORY_COUNTRY_IE_IGNORE BIT(4)
#define REGULATORY_ENABLE_RELAX_NO_IR BIT(5)
#define REGULATORY_WIPHY_SELF_MANAGED BIT(7)
struct wiphy_wowlan_support { u32 flags; int n_patterns, pattern_max_len, pattern_min_len, max_pkt_offset,
                              max_nd_match_sets; const void* tcp; };
#define WIPHY_WOWLAN_MAGIC_PKT BIT(1)
#define WIPHY_WOWLAN_DISCONNECT BIT(2)
#define WIPHY_WOWLAN_NET_DETECT BIT(8)
struct wiphy_iftype_ext_capab { enum nl80211_iftype iftype; const u8 *extended_capabilities,
                                *extended_capabilities_mask; u8 extended_capabilities_len; u16 eml_capabilities,
                                mld_capa_and_ops; };
#define WIPHY_FLAG_SUPPORTS_MLO BIT(1)
#define WIPHY_FLAG_SPLIT_SCAN_6GHZ BIT(2)
#define WIPHY_FLAG_HAS_REMAIN_ON_CHANNEL BIT(3)
#define WIPHY_FLAG_SUPPORTS_TDLS BIT(15)
#define WIPHY_FLAG_TDLS_EXTERNAL_SETUP BIT(16)
#define WIPHY_FLAG_AP_UAPSD BIT(14)
#define WIPHY_FLAG_HAS_CHANNEL_SWITCH BIT(23)
#define WIPHY_FLAG_SUPPORTS_EXT_KEK_KCK BIT(24)
struct wiphy {
    struct device dev;
    u8 perm_addr[ETH_ALEN], addr_mask[ETH_ALEN];
    struct ieee80211_supported_band* bands[NUM_NL80211_BANDS];
    u16 interface_modes, max_scan_ie_len, max_sched_scan_ie_len, max_remain_on_channel_duration;
    u32 flags, features, available_antennas_tx, available_antennas_rx, rts_threshold, regulatory_flags,
        max_sched_scan_plans, max_sched_scan_plan_interval, max_sched_scan_plan_iterations;
    u8 max_scan_ssids, max_sched_scan_ssids, max_match_sets, max_sched_scan_reqs;
    const struct ieee80211_iface_combination* iface_combinations;
    int n_iface_combinations;
    const struct cfg80211_sar_capa* sar_capa;
    const struct wiphy_wowlan_support* wowlan;
    const struct wiphy_iftype_ext_capab* iftype_ext_capab;
    unsigned num_iftype_ext_capab;
    struct { u64 peer, vif; u8 max_retry; } tid_config_support;
    char fw_version[ETHTOOL_FWVERS_LEN];
    void (*reg_notifier)(struct wiphy* wiphy, struct regulatory_request* request);
    struct ieee80211_hw* hw;   /* wiphy_to_ieee80211_hw() */
};
#define wiphy_to_ieee80211_hw(w) ((w)->hw)
#define wiphy_ext_feature_set(wiphy, f) ((void)0)
#define wiphy_rfkill_set_hw_state(w, b) ((void)0)
#define wiphy_rfkill_start_polling(w) ((void)0)
#define wiphy_rfkill_stop_polling(w) ((void)0)
#define wiphy_lock(w) ((void)0)   /* every entry holds rtw89_glue.c's lock */
#define wiphy_unlock(w) ((void)0)
#define wiphy_name(w) "nbt_wifi"
int regulatory_hint(struct wiphy* wiphy, const char* alpha2);
/* mac80211's wiphy work: on rtw89_glue.c's queue (struct work_struct) */
struct wiphy_work;
typedef void (*wiphy_work_func_t)(struct wiphy* w, struct wiphy_work* work);
struct wiphy_work { struct work_struct work; wiphy_work_func_t func; };
struct wiphy_delayed_work { struct wiphy_work work; };
void rtw89_wiphy_work_run(struct work_struct* w);
#define wiphy_work_init(w, f) ((w)->work.func = rtw89_wiphy_work_run, (w)->work.pending = 0, (w)->func = (f))
#define wiphy_work_queue(wi, w) rtw88_queue_work(&(w)->work, 0)
#define wiphy_work_cancel(wi, w) ((void)rtw88_cancel_work(&(w)->work))
#define wiphy_work_flush(wi, w) ((void)0)
#define wiphy_delayed_work_init(d, f) wiphy_work_init(&(d)->work, f)
#define wiphy_delayed_work_queue(wi, d, t) (rtw88_cancel_work(&(d)->work.work), rtw88_queue_work(&(d)->work.work, t))
#define wiphy_delayed_work_cancel(wi, d) ((void)rtw88_cancel_work(&(d)->work.work))
#define wiphy_delayed_work_flush(wi, d) ((void)0)
#define wiphy_delayed_work_pending(wi, d) ((d)->work.work.pending)

struct ieee80211_conf { u32 flags; int power_level, dynamic_ps_timeout; u16 listen_interval; u8 ps_dtim_period,
                        long_frame_max_tx_count, short_frame_max_tx_count; struct cfg80211_chan_def chandef;
                        bool radar_enabled; enum ieee80211_smps_mode smps_mode; };
#define IEEE80211_CONF_MONITOR BIT(0)
#define IEEE80211_CONF_PS BIT(1)
#define IEEE80211_CONF_IDLE BIT(2)
#define IEEE80211_CONF_CHANGE_SMPS BIT(1)
#define IEEE80211_CONF_CHANGE_LISTEN_INTERVAL BIT(2)
#define IEEE80211_CONF_CHANGE_MONITOR BIT(3)
#define IEEE80211_CONF_CHANGE_PS BIT(4)
#define IEEE80211_CONF_CHANGE_POWER BIT(5)
#define IEEE80211_CONF_CHANGE_CHANNEL BIT(6)
#define IEEE80211_CONF_CHANGE_RETRY_LIMITS BIT(7)
#define IEEE80211_CONF_CHANGE_IDLE BIT(8)
struct ieee80211_hw {
    struct ieee80211_conf conf;
    struct wiphy* wiphy;
    const char* rate_control_algorithm;
    void* priv;
    unsigned extra_tx_headroom, extra_beacon_tailroom;
    int vif_data_size, sta_data_size, chanctx_data_size, txq_data_size;
    u16 queues, max_listen_interval;
    s8 max_signal;
    u8 max_rates, max_report_rates, max_rate_tries;
    u16 max_rx_aggregation_subframes, max_tx_aggregation_subframes;
    u8 max_tx_fragments, offchannel_tx_hw_queue, radiotap_mcs_details;
    u16 radiotap_vht_details;
    struct { int units_pos; s16 accuracy; } radiotap_timestamp;
    u8 uapsd_queues, uapsd_max_sp_len, tx_sk_pacing_shift, weight_multiplier;
    u32 max_mtu;
};
#define ieee80211_hw_set(hw, flag) ((void)0)   /* mac80211's own behaviour: rtw89_glue.c is mac80211 here */
#define ieee80211_hw_check(hw, flag) 0
#define SET_IEEE80211_PERM_ADDR(hw, addr) ((void)0)
#define SET_IEEE80211_DEV(hw, d) ((void)0)

/* ---- interfaces, links, stations ---- */
struct cfg80211_bitrate_mask { struct { u32 legacy; u8 ht_mcs[IEEE80211_HT_MCS_MASK_LEN]; u16 vht_mcs[8], he_mcs[8];
                                        enum nl80211_txrate_gi gi; enum nl80211_he_gi he_gi;
                                        enum nl80211_he_ltf he_ltf; u16 eht_mcs[8]; enum nl80211_eht_gi eht_gi;
                                        enum nl80211_eht_ltf eht_ltf; } control[NUM_NL80211_BANDS]; };
struct ieee80211_mu_group_data { u8 membership[8], position[16]; };
struct ieee80211_p2p_noa_desc { u8 count; __le32 duration, interval, start_time; } __packed;
struct ieee80211_p2p_noa_attr { u8 index, oppps_ctwindow; struct ieee80211_p2p_noa_desc desc[4]; } __packed;
struct cfg80211_he_bss_color { u8 color; bool enabled, partial; };
struct ieee80211_parsed_tpe_eirp { bool valid; s8 power[5]; u8 count; };
struct ieee80211_parsed_tpe_psd { bool valid; s8 power[16]; u8 count, n; };
struct ieee80211_parsed_tpe { struct ieee80211_parsed_tpe_eirp max_local[2], max_reg_client[2];
                              struct ieee80211_parsed_tpe_psd psd_local[2], psd_reg_client[2]; };
struct cfg80211_bss_ies { u64 tsf; int len; bool from_beacon; u8 data[]; };
struct cfg80211_bss { struct ieee80211_channel* channel; const struct cfg80211_bss_ies* ies; u16 beacon_interval,
                      capability; s32 signal; u8 bssid[ETH_ALEN]; };
struct ieee80211_vif;
struct ieee80211_bss_conf {
    struct ieee80211_vif* vif;
    struct cfg80211_bss* bss;
    const u8* bssid;
    unsigned link_id;
    u8 addr[ETH_ALEN] __aligned(2);
    bool he_support, use_cts_prot, use_short_preamble, use_short_slot, enable_beacon;
    u8 dtim_period;
    u16 beacon_int, assoc_capability;
    u32 basic_rates;
    struct ieee80211_rate* beacon_rate;
    u16 ht_operation_mode;
    s32 cqm_rssi_thold;
    u32 cqm_rssi_hyst;
    s32 cqm_rssi_low, cqm_rssi_high;
    struct ieee80211_chan_req chanreq;
    struct ieee80211_mu_group_data mu_group;
    bool qos, hidden_ssid;
    int txpower;
    struct ieee80211_p2p_noa_attr p2p_noa_attr;
    bool nontransmitted;
    u8 transmitter_bssid[ETH_ALEN], bssid_index, bssid_indicator;
    struct { u32 params; u16 nss_set; } he_oper;
    struct cfg80211_he_bss_color he_bss_color;
    enum ieee80211_ap_reg_power power_type;
    struct ieee80211_parsed_tpe tpe;
    bool eht_support, csa_active;
};
struct ieee80211_vif_cfg { bool assoc, ibss_joined, ibss_creator, ps; u16 aid, eml_cap, eml_med_sync_delay, mld_capa_op;
                           __be32 arp_addr_list[4]; int arp_addr_cnt; u8 ssid[IEEE80211_MAX_SSID_LEN]; size_t ssid_len;
                           bool s1g, idle; u8 ap_addr[ETH_ALEN] __aligned(2); };
struct ieee80211_txq;
struct ieee80211_vif {
    enum nl80211_iftype type;
    struct ieee80211_vif_cfg cfg;
    struct ieee80211_bss_conf bss_conf;
    struct ieee80211_bss_conf* link_conf[IEEE80211_MLD_MAX_NUM_LINKS];
    u16 valid_links, active_links, dormant_links, suspended_links;
    u8 addr[ETH_ALEN] __aligned(2);
    bool p2p;
    u8 cab_queue, hw_queue[IEEE80211_NUM_ACS];
    struct ieee80211_txq* txq;
    u32 driver_flags, offload_flags;
    bool probe_req_reg, rx_mcast_action_reg;
    u8 drv_priv[] __aligned(sizeof(void*));
};
#define IEEE80211_VIF_BEACON_FILTER BIT(0)
#define IEEE80211_VIF_SUPPORTS_CQM_RSSI BIT(1)
#define IEEE80211_VIF_SUPPORTS_UAPSD BIT(2)
#define ieee80211_vif_type_p2p(vif) ((vif)->type)
#define ieee80211_vif_is_mld(vif) ((vif)->valid_links != 0)
#define ieee80211_vif_usable_links(vif) ((u16)((vif)->valid_links & ~(vif)->dormant_links))
#define ieee80211_set_active_links(vif, l) (-EOPNOTSUPP)   /* MLO: a station's */
#define ieee80211_beacon_cntdwn_is_complete(vif, link) false
#define ieee80211_csa_finish(vif, link) ((void)0)
#define ieee80211_beacon_loss(vif) ((void)0)
#define ieee80211_connection_loss(vif) ((void)0)
#define ieee80211_cqm_rssi_notify(vif, e, level, gfp) ((void)0)
struct ieee80211_sta_aggregates { u16 max_amsdu_len, max_rc_amsdu_len, max_tid_amsdu_len[IEEE80211_NUM_TIDS]; };
struct ieee80211_sta;
struct ieee80211_link_sta {
    struct ieee80211_sta* sta;
    u8 addr[ETH_ALEN], link_id;
    enum ieee80211_smps_mode smps_mode;
    u32 supp_rates[NUM_NL80211_BANDS];
    struct ieee80211_sta_ht_cap ht_cap;
    struct ieee80211_sta_vht_cap vht_cap;
    struct ieee80211_sta_he_cap he_cap;
    struct ieee80211_he_6ghz_capa he_6ghz_capa;
    struct ieee80211_sta_eht_cap eht_cap;
    struct ieee80211_sta_aggregates agg;
    u8 rx_nss;
    enum ieee80211_sta_rx_bandwidth bandwidth;
};
struct ieee80211_sta {
    u8 addr[ETH_ALEN] __aligned(2);
    u16 aid, max_rx_aggregation_subframes;
    bool wme;
    u8 uapsd_queues, max_sp;
    bool tdls, tdls_initiator, mfp, mlo, spp_amsdu;
    u8 max_amsdu_subframes;
    struct ieee80211_sta_aggregates* cur;
    bool support_p2p_ps;
    struct ieee80211_txq* txq[IEEE80211_NUM_TIDS + 1];
    u16 valid_links;
    struct ieee80211_link_sta deflink;
    struct ieee80211_link_sta* link[IEEE80211_MLD_MAX_NUM_LINKS];
    u8 drv_priv[] __aligned(sizeof(void*));
};
#define ieee80211_sta_recalc_aggregates(sta) ((void)0)
#define ieee80211_sta_ps_transition(sta, ps) 0
#define ieee80211_sta_pspoll(sta) ((void)0)
#define ieee80211_sta_uapsd_trigger(sta, tid) ((void)0)
struct ieee80211_key_conf { atomic64_t tx_pn; u32 cipher; u8 icv_len, iv_len, hw_key_idx; s8 keyidx; u16 flags;
                            s8 link_id; u8 keylen; u8 key[]; };
#define IEEE80211_KEY_FLAG_GENERATE_IV_MGMT BIT(0)
#define IEEE80211_KEY_FLAG_GENERATE_IV BIT(1)
#define IEEE80211_KEY_FLAG_GENERATE_MMIC BIT(2)
#define IEEE80211_KEY_FLAG_PAIRWISE BIT(3)
#define IEEE80211_KEY_FLAG_SW_MGMT_TX BIT(4)
#define IEEE80211_KEY_FLAG_PUT_IV_SPACE BIT(5)
#define IEEE80211_KEY_FLAG_RX_MGMT BIT(6)
#define IEEE80211_KEY_FLAG_RESERVE_TAILROOM BIT(7)
#define IEEE80211_KEY_FLAG_PUT_MIC_SPACE BIT(8)
#define IEEE80211_KEY_FLAG_NO_AUTO_TX BIT(9)
#define IEEE80211_KEY_FLAG_GENERATE_MMIE BIT(10)
#define IEEE80211_KEY_FLAG_SPP_AMSDU BIT(11)
#define ieee80211_iter_keys(hw, vif, it, data) ((void)0)   /* no keys: nbt_wifi's WPA2 is its own (frames go protected) */
#define ieee80211_iter_keys_rcu(hw, vif, it, data) ((void)0)
#define ieee80211_key_len(c) 0
struct ieee80211_ampdu_params { enum ieee80211_ampdu_mlme_action action; struct ieee80211_sta* sta; u16 tid, ssn,
                                buf_size; bool amsdu; u16 timeout; };
#define ieee80211_start_tx_ba_session(sta, tid, t) (-EOPNOTSUPP)
#define ieee80211_stop_tx_ba_session(sta, tid) 0
#define ieee80211_stop_tx_ba_cb_irqsafe(vif, ra, tid) ((void)0)
struct station_info { u64 filled; struct rate_info txrate; };
#define IEEE80211_RC_BW_CHANGED BIT(0)
#define IEEE80211_RC_SMPS_CHANGED BIT(1)
#define IEEE80211_RC_SUPP_RATES_CHANGED BIT(2)
#define IEEE80211_RC_NSS_CHANGED BIT(3)
#define BSS_CHANGED_ASSOC BIT_ULL(0)
#define BSS_CHANGED_ERP_CTS_PROT BIT_ULL(1)
#define BSS_CHANGED_ERP_PREAMBLE BIT_ULL(2)
#define BSS_CHANGED_ERP_SLOT BIT_ULL(3)
#define BSS_CHANGED_HT BIT_ULL(4)
#define BSS_CHANGED_BASIC_RATES BIT_ULL(5)
#define BSS_CHANGED_BEACON_INT BIT_ULL(6)
#define BSS_CHANGED_BSSID BIT_ULL(7)
#define BSS_CHANGED_BEACON BIT_ULL(8)
#define BSS_CHANGED_BEACON_ENABLED BIT_ULL(9)
#define BSS_CHANGED_CQM BIT_ULL(10)
#define BSS_CHANGED_IBSS BIT_ULL(11)
#define BSS_CHANGED_ARP_FILTER BIT_ULL(12)
#define BSS_CHANGED_QOS BIT_ULL(13)
#define BSS_CHANGED_IDLE BIT_ULL(14)
#define BSS_CHANGED_SSID BIT_ULL(15)
#define BSS_CHANGED_AP_PROBE_RESP BIT_ULL(16)
#define BSS_CHANGED_PS BIT_ULL(17)
#define BSS_CHANGED_TXPOWER BIT_ULL(18)
#define BSS_CHANGED_P2P_PS BIT_ULL(19)
#define BSS_CHANGED_BEACON_INFO BIT_ULL(20)
#define BSS_CHANGED_BANDWIDTH BIT_ULL(21)
#define BSS_CHANGED_OCB BIT_ULL(22)
#define BSS_CHANGED_MU_GROUPS BIT_ULL(23)
#define BSS_CHANGED_KEEP_ALIVE BIT_ULL(24)
#define BSS_CHANGED_MCAST_RATE BIT_ULL(25)
#define BSS_CHANGED_FTM_RESPONDER BIT_ULL(26)
#define BSS_CHANGED_TWT BIT_ULL(27)
#define BSS_CHANGED_HE_OBSS_PD BIT_ULL(28)
#define BSS_CHANGED_HE_BSS_COLOR BIT_ULL(29)
#define BSS_CHANGED_FILS_DISCOVERY BIT_ULL(30)
#define BSS_CHANGED_UNSOL_BCAST_PROBE_RESP BIT_ULL(31)
#define BSS_CHANGED_MLD_VALID_LINKS BIT_ULL(33)
#define BSS_CHANGED_MLD_TTLM BIT_ULL(34)
#define BSS_CHANGED_TPE BIT_ULL(35)
#define FIF_ALLMULTI BIT(1)
#define FIF_FCSFAIL BIT(2)
#define FIF_PLCPFAIL BIT(3)
#define FIF_BCN_PRBRESP_PROMISC BIT(4)
#define FIF_CONTROL BIT(5)
#define FIF_OTHER_BSS BIT(6)
#define FIF_PSPOLL BIT(7)
#define FIF_PROBE_REQ BIT(8)

/* ---- tx ---- */
struct ieee80211_tx_control { struct ieee80211_sta* sta; };
struct ieee80211_tx_rate { s8 idx; u16 count:5, flags:11; } __packed;
enum mac80211_rate_control_flags { IEEE80211_TX_RC_USE_RTS_CTS = BIT(0), IEEE80211_TX_RC_USE_CTS_PROTECT = BIT(1),
                                   IEEE80211_TX_RC_USE_SHORT_PREAMBLE = BIT(2), IEEE80211_TX_RC_MCS = BIT(3),
                                   IEEE80211_TX_RC_GREEN_FIELD = BIT(4), IEEE80211_TX_RC_40_MHZ_WIDTH = BIT(5),
                                   IEEE80211_TX_RC_DUP_DATA = BIT(6), IEEE80211_TX_RC_SHORT_GI = BIT(7),
                                   IEEE80211_TX_RC_VHT_MCS = BIT(8), IEEE80211_TX_RC_80_MHZ_WIDTH = BIT(9),
                                   IEEE80211_TX_RC_160_MHZ_WIDTH = BIT(10) };
/* skb->cb as mac80211 lays it out (40 bytes of driver_data over control and status) */
struct ieee80211_tx_info {
    u32 flags;
    u32 band:3, status_data_idr:1, status_data:13, hw_queue:4, tx_time_est:10;
    union {
        struct {
            union {
                struct { struct ieee80211_tx_rate rates[IEEE80211_TX_MAX_RATES]; s8 rts_cts_rate_idx;
                         u8 use_rts:1, use_cts_prot:1, short_preamble:1, skip_table:1, antennas:2; };
                unsigned long jiffies_;
            };
            struct ieee80211_vif* vif;
            struct ieee80211_key_conf* hw_key;
            u32 flags;
        } control;
        struct {
            struct ieee80211_tx_rate rates[IEEE80211_TX_MAX_RATES];
            s32 ack_signal;
            u8 ampdu_ack_len, ampdu_len, antenna, pad;
            u16 tx_time;
            u8 flags, pad2;
            void* status_driver_data[16 / sizeof(void*)];
        } status;
        void* driver_data[40 / sizeof(void*)];
    };
};
#define IEEE80211_SKB_CB(skb) ((struct ieee80211_tx_info*)(skb)->cb)
#define IEEE80211_TX_CTL_REQ_TX_STATUS BIT(0)
#define IEEE80211_TX_CTL_ASSIGN_SEQ BIT(1)
#define IEEE80211_TX_CTL_NO_ACK BIT(2)
#define IEEE80211_TX_CTL_CLEAR_PS_FILT BIT(3)
#define IEEE80211_TX_CTL_FIRST_FRAGMENT BIT(4)
#define IEEE80211_TX_CTL_SEND_AFTER_DTIM BIT(5)
#define IEEE80211_TX_CTL_AMPDU BIT(6)
#define IEEE80211_TX_CTL_INJECTED BIT(7)
#define IEEE80211_TX_STAT_TX_FILTERED BIT(8)
#define IEEE80211_TX_STAT_ACK BIT(9)
#define IEEE80211_TX_STAT_AMPDU BIT(10)
#define IEEE80211_TX_CTL_TX_OFFCHAN BIT(25)
#define IEEE80211_TX_CTL_NO_CCK_RATE BIT(27)
#define IEEE80211_TX_STAT_NOACK_TRANSMITTED BIT(31)
#define IEEE80211_TX_CTRL_PORT_CTRL_PROTO BIT(0)
#define ieee80211_tx_info_clear_status(i) memset(&(i)->status, 0, sizeof((i)->status))
#define ieee80211_tx_status_irqsafe(hw, skb) kfree_skb(skb)   /* no reports asked for (nbt_wifi's own retries) */
#define ieee80211_free_txskb(hw, skb) kfree_skb(skb)
#define ieee80211_purge_tx_queue(hw, q) skb_queue_purge(q)
struct ieee80211_txq { struct ieee80211_vif* vif; struct ieee80211_sta* sta; u8 tid, ac;
                       u8 drv_priv[] __aligned(sizeof(void*)); };
/* mac80211's own Tx queues: nbt_wifi hands every frame to rtw89_ops.tx, none wait in a txq */
#define ieee80211_tx_dequeue(hw, txq) ((struct sk_buff*)0)
#define ieee80211_tx_dequeue_ni(hw, txq) ((struct sk_buff*)0)
#define ieee80211_next_txq(hw, ac) ((struct ieee80211_txq*)0)
#define ieee80211_return_txq(hw, txq, force) ((void)0)
#define ieee80211_schedule_txq(hw, txq) ((void)0)
#define ieee80211_txq_schedule_start(hw, ac) ((void)0)
#define ieee80211_txq_schedule_end(hw, ac) ((void)0)
#define ieee80211_txq_get_depth(txq, cnt, bytes) (*(cnt) = 0, (void)(bytes))
#define ieee80211_stop_queues(hw) ((void)0)
#define ieee80211_wake_queues(hw) ((void)0)
#define skb_get_queue_mapping(skb) ((skb)->queue_mapping)
#define timer_container_of(var, t, field) container_of(t, __typeof__(*(var)), field)

/* ---- rx ---- */
struct ieee80211_rx_status {
    u64 mactime;
    u64 boottime_ns;
    u32 device_timestamp, ampdu_reference, flag;
    u16 freq:13, freq_offset:1;
    u8 enc_flags;
    u8 encoding:3, bw:4;
    union { struct { u8 he_ru:3, he_gi:2, he_dcm:1; }; struct { u8 ru:4, gi:2; } eht; };
    u8 rate_idx, nss, rx_flags, band, antenna;
    s8 signal;
    u8 chains;
    s8 chain_signal[IEEE80211_MAX_CHAINS];
    u8 zero_length_psdu_type;
    u8 link_valid:1, link_id:4;
};
#define IEEE80211_SKB_RXCB(skb) ((struct ieee80211_rx_status*)(skb)->cb)
#define RX_FLAG_MMIC_ERROR BIT(0)
#define RX_FLAG_DECRYPTED BIT(1)
#define RX_FLAG_MACTIME_PLCP_START BIT(2)
#define RX_FLAG_MMIC_STRIPPED BIT(3)
#define RX_FLAG_IV_STRIPPED BIT(4)
#define RX_FLAG_FAILED_FCS_CRC BIT(5)
#define RX_FLAG_FAILED_PLCP_CRC BIT(6)
#define RX_FLAG_MACTIME_IS_RTAP_TS64 BIT(7)
#define RX_FLAG_NO_SIGNAL_VAL BIT(8)
#define RX_FLAG_AMPDU_DETAILS BIT(9)
#define RX_FLAG_PN_VALIDATED BIT(10)
#define RX_FLAG_DUP_VALIDATED BIT(11)
#define RX_FLAG_AMPDU_LAST_KNOWN BIT(12)
#define RX_FLAG_AMPDU_IS_LAST BIT(13)
#define RX_FLAG_AMPDU_DELIM_CRC_ERROR BIT(14)
#define RX_FLAG_MACTIME BIT(16) | BIT(17)
#define RX_FLAG_MACTIME_START (2 << 16)
#define RX_FLAG_ONLY_MONITOR BIT(18)
#define RX_FLAG_SKIP_MONITOR BIT(19)
#define RX_FLAG_AMSDU_MORE BIT(20)
#define RX_FLAG_RADIOTAP_TLV_AT_END BIT(21)
#define RX_FLAG_MIC_STRIPPED BIT(22)
#define RX_FLAG_ALLOW_SAME_PN BIT(23)
#define RX_FLAG_ICV_STRIPPED BIT(24)
#define RX_FLAG_AMPDU_EOF_BIT BIT(25)
#define RX_FLAG_AMPDU_EOF_BIT_KNOWN BIT(26)
#define RX_FLAG_RADIOTAP_HE BIT(27)
#define RX_FLAG_RADIOTAP_HE_MU BIT(28)
#define RX_FLAG_RADIOTAP_LSIG BIT(29)
#define RX_FLAG_NO_PSDU BIT(30)
#define RX_FLAG_8023 BIT(31)
#define RX_FLAG_RADIOTAP_VHT BIT(15)
#define RX_ENC_FLAG_SHORTPRE BIT(0)
#define RX_ENC_FLAG_SHORT_GI BIT(2)
#define RX_ENC_FLAG_HT_GF BIT(3)
#define RX_ENC_FLAG_STBC_MASK (BIT(4) | BIT(5))
#define RX_ENC_FLAG_LDPC BIT(6)
#define RX_ENC_FLAG_BF BIT(7)
#define RX_ENC_FLAG_STBC_SHIFT 4
struct napi_struct;
void ieee80211_rx_napi(struct ieee80211_hw* hw, struct ieee80211_sta* sta, struct sk_buff* skb, struct napi_struct* napi);
#define ieee80211_rx_irqsafe(hw, skb) ieee80211_rx_napi(hw, 0, skb, 0)

/* radiotap (monitor mode only: never reached, IEEE80211_CONF_MONITOR is never set; layouts (mem)) */
struct ieee80211_radiotap_vht { __le16 known; u8 flags, bandwidth, mcs_nss[4], coding, group_id; __le16 partial_aid; } __packed;
struct ieee80211_radiotap_he { __le16 data1, data2, data3, data4, data5, data6; } __packed;
struct ieee80211_radiotap_he_mu { __le16 flags1, flags2; u8 ru_ch1[4], ru_ch2[4]; } __packed;
struct ieee80211_radiotap_tlv { __le16 type, len; u8 data[]; } __packed;
struct ieee80211_radiotap_eht { __le32 known, data[9], user_info[]; } __packed;
struct ieee80211_radiotap_eht_usig { __le32 common, value, mask; } __packed;
#define IEEE80211_RADIOTAP_EHT 34
#define IEEE80211_RADIOTAP_EHT_USIG 33
#define IEEE80211_RADIOTAP_MCS_HAVE_STBC 0x20
#define IEEE80211_RADIOTAP_MCS_HAVE_FEC 0x10
#define IEEE80211_RADIOTAP_VHT_KNOWN_STBC 0x0001
#define IEEE80211_RADIOTAP_VHT_KNOWN_BEAMFORMED 0x0020
#define IEEE80211_RADIOTAP_HE_DATA1_FORMAT_SU 0x0000
#define IEEE80211_RADIOTAP_HE_DATA1_FORMAT_EXT_SU 0x0001
#define IEEE80211_RADIOTAP_HE_DATA1_FORMAT_MU 0x0002
#define IEEE80211_RADIOTAP_HE_DATA1_FORMAT_TRIG 0x0003
#define IEEE80211_RADIOTAP_HE_DATA1_FORMAT_MASK 0x0003
#define IEEE80211_RADIOTAP_HE_DATA1_BSS_COLOR_KNOWN 0x0004
#define IEEE80211_RADIOTAP_HE_DATA1_BEAM_CHANGE_KNOWN 0x0008
#define IEEE80211_RADIOTAP_HE_DATA1_UL_DL_KNOWN 0x0010
#define IEEE80211_RADIOTAP_HE_DATA1_DATA_MCS_KNOWN 0x0020
#define IEEE80211_RADIOTAP_HE_DATA1_CODING_KNOWN 0x0080
#define IEEE80211_RADIOTAP_HE_DATA1_LDPC_XSYMSEG_KNOWN 0x0100
#define IEEE80211_RADIOTAP_HE_DATA1_STBC_KNOWN 0x0200
#define IEEE80211_RADIOTAP_HE_DATA1_SPTL_REUSE_KNOWN 0x0400
#define IEEE80211_RADIOTAP_HE_DATA1_SPTL_REUSE2_KNOWN 0x0800
#define IEEE80211_RADIOTAP_HE_DATA1_SPTL_REUSE3_KNOWN 0x1000
#define IEEE80211_RADIOTAP_HE_DATA1_SPTL_REUSE4_KNOWN 0x2000
#define IEEE80211_RADIOTAP_HE_DATA1_BW_RU_ALLOC_KNOWN 0x4000
#define IEEE80211_RADIOTAP_HE_DATA1_DOPPLER_KNOWN 0x8000
#define IEEE80211_RADIOTAP_HE_DATA2_GI_KNOWN 0x0002
#define IEEE80211_RADIOTAP_HE_DATA2_TXBF_KNOWN 0x0010
#define IEEE80211_RADIOTAP_HE_DATA2_PE_DISAMBIG_KNOWN 0x0020
#define IEEE80211_RADIOTAP_HE_DATA2_TXOP_KNOWN 0x0040
#define IEEE80211_RADIOTAP_HE_DATA2_MIDAMBLE_KNOWN 0x0080
#define IEEE80211_RADIOTAP_HE_DATA2_PRE_FEC_PAD_KNOWN 0x0008
#define IEEE80211_RADIOTAP_HE_DATA3_BSS_COLOR 0x003f
#define IEEE80211_RADIOTAP_HE_DATA3_BEAM_CHANGE 0x0040
#define IEEE80211_RADIOTAP_HE_DATA3_UL_DL 0x0080
#define IEEE80211_RADIOTAP_HE_DATA3_LDPC_XSYMSEG 0x2000
#define IEEE80211_RADIOTAP_HE_DATA4_SU_MU_SPTL_REUSE 0x000f
#define IEEE80211_RADIOTAP_HE_DATA4_TB_SPTL_REUSE1 0x000f
#define IEEE80211_RADIOTAP_HE_DATA4_TB_SPTL_REUSE2 0x00f0
#define IEEE80211_RADIOTAP_HE_DATA4_TB_SPTL_REUSE3 0x0f00
#define IEEE80211_RADIOTAP_HE_DATA4_TB_SPTL_REUSE4 0xf000
#define IEEE80211_RADIOTAP_HE_DATA5_TXBF 0x1000
#define IEEE80211_RADIOTAP_HE_DATA5_PE_DISAMBIG 0x8000
#define IEEE80211_RADIOTAP_HE_DATA5_PRE_FEC_PAD 0x3000
#define IEEE80211_RADIOTAP_HE_DATA6_DOPPLER 0x0010
#define IEEE80211_RADIOTAP_HE_DATA6_TXOP 0x7f00
#define IEEE80211_RADIOTAP_HE_DATA6_MIDAMBLE_PDCTY 0x8000
#define IEEE80211_RADIOTAP_HE_MU_FLAGS1_SIG_B_MCS 0x000f
#define IEEE80211_RADIOTAP_HE_MU_FLAGS1_SIG_B_MCS_KNOWN 0x0010
#define IEEE80211_RADIOTAP_HE_MU_FLAGS1_SIG_B_DCM 0x0020
#define IEEE80211_RADIOTAP_HE_MU_FLAGS1_SIG_B_DCM_KNOWN 0x0040
#define IEEE80211_RADIOTAP_HE_MU_FLAGS1_CH2_CTR_26T_RU_KNOWN 0x0080
#define IEEE80211_RADIOTAP_HE_MU_FLAGS1_CH1_RU_KNOWN 0x0100
#define IEEE80211_RADIOTAP_HE_MU_FLAGS1_CH2_RU_KNOWN 0x0200
#define IEEE80211_RADIOTAP_HE_MU_FLAGS1_CH1_CTR_26T_RU_KNOWN 0x1000
#define IEEE80211_RADIOTAP_HE_MU_FLAGS1_CH1_CTR_26T_RU 0x2000
#define IEEE80211_RADIOTAP_HE_MU_FLAGS1_SIG_B_COMP_KNOWN 0x4000
#define IEEE80211_RADIOTAP_HE_MU_FLAGS1_SIG_B_SYMS_USERS_KNOWN 0x8000
#define IEEE80211_RADIOTAP_HE_MU_FLAGS2_BW_FROM_SIG_A_BW 0x0003
#define IEEE80211_RADIOTAP_HE_MU_FLAGS2_BW_FROM_SIG_A_BW_KNOWN 0x0004
#define IEEE80211_RADIOTAP_HE_MU_FLAGS2_SIG_B_COMP 0x0008
#define IEEE80211_RADIOTAP_HE_MU_FLAGS2_SIG_B_SYMS_USERS 0x00f0
#define IEEE80211_RADIOTAP_HE_MU_FLAGS2_PUNC_FROM_SIG_A_BW 0x0300
#define IEEE80211_RADIOTAP_HE_MU_FLAGS2_PUNC_FROM_SIG_A_BW_KNOWN 0x0400
#define IEEE80211_RADIOTAP_HE_MU_FLAGS2_CH2_CTR_26T_RU 0x0800
#define IEEE80211_RADIOTAP_EHT_KNOWN_GI 0x00000020
#define IEEE80211_RADIOTAP_EHT_DATA0_GI 0x00006000
#define IEEE80211_RADIOTAP_EHT_USER_INFO_MCS_KNOWN 0x00000002
#define IEEE80211_RADIOTAP_EHT_USER_INFO_CODING_KNOWN 0x00000004
#define IEEE80211_RADIOTAP_EHT_USER_INFO_NSS_KNOWN_O 0x00000010
#define IEEE80211_RADIOTAP_EHT_USER_INFO_MCS 0x0001e000
#define IEEE80211_RADIOTAP_EHT_USER_INFO_CODING 0x00100000
#define IEEE80211_RADIOTAP_EHT_USER_INFO_NSS_O 0x000f0000
#define IEEE80211_RADIOTAP_EHT_USIG_COMMON_BW_KNOWN 0x00000004
#define IEEE80211_RADIOTAP_EHT_USIG_COMMON_BW 0x00038000
#define IEEE80211_RADIOTAP_EHT_USIG_COMMON_BW_20MHZ 0
#define IEEE80211_RADIOTAP_EHT_USIG_COMMON_BW_40MHZ 1
#define IEEE80211_RADIOTAP_EHT_USIG_COMMON_BW_80MHZ 2
#define IEEE80211_RADIOTAP_EHT_USIG_COMMON_BW_160MHZ 3
#define IEEE80211_RADIOTAP_EHT_USIG_COMMON_BW_320MHZ_1 4

/* ---- scan, remain on channel, wowlan, TID config: a station's, never reached by an access point ---- */
struct cfg80211_ssid { u8 ssid[IEEE80211_MAX_SSID_LEN]; u8 ssid_len; };
struct cfg80211_match_set { struct cfg80211_ssid ssid; s32 rssi_thold; };
struct cfg80211_scan_6ghz_params { u32 short_ssid; u32 channel_idx; u8 bssid[ETH_ALEN]; bool unsolicited_probe,
                                   short_ssid_valid, psc_no_listen; s8 psd_20; };
struct cfg80211_scan_request { int n_ssids; struct cfg80211_ssid* ssids; u32 n_channels; const u8* ie; size_t ie_len;
                               u16 duration; bool duration_mandatory, no_cck; u32 flags; u8 mac_addr[ETH_ALEN],
                               mac_addr_mask[ETH_ALEN], bssid[ETH_ALEN]; struct wiphy* wiphy; u32 n_6ghz_params;
                               struct cfg80211_scan_6ghz_params* scan_6ghz_params; s8 tsf_report_link_id;
                               struct ieee80211_channel* channels[]; };
struct ieee80211_scan_ies { const u8* ies[NUM_NL80211_BANDS]; size_t len[NUM_NL80211_BANDS]; const u8* common_ies;
                            size_t common_ie_len; };
struct ieee80211_scan_request { struct ieee80211_scan_ies ies; struct cfg80211_scan_request req; };
struct cfg80211_scan_info { u64 scan_start_tsf; u8 tsf_bssid[ETH_ALEN]; bool aborted; };
struct cfg80211_sched_scan_plan { u32 interval, iterations; };
struct cfg80211_sched_scan_request { u64 reqid; struct cfg80211_ssid* ssids; int n_ssids; u32 n_channels;
                                     const u8* ie; size_t ie_len; u32 flags; struct cfg80211_match_set* match_sets;
                                     int n_match_sets; s32 min_rssi_thold; u32 delay;
                                     struct cfg80211_sched_scan_plan* scan_plans; int n_scan_plans;
                                     u8 mac_addr[ETH_ALEN], mac_addr_mask[ETH_ALEN];
                                     struct ieee80211_channel* channels[]; };
struct cfg80211_pkt_pattern { const u8 *mask, *pattern; int pattern_len, pkt_offset; };
struct cfg80211_wowlan { bool any, disconnect, magic_pkt, gtk_rekey_failure, eap_identity_req, four_way_handshake,
                         rfkill_release; struct cfg80211_pkt_pattern* patterns; void* tcp; int n_patterns;
                         struct cfg80211_sched_scan_request* nd_config; };
struct cfg80211_gtk_rekey_data { const u8 *kek, *kck, *replay_ctr; u32 akm; u8 kek_len, kck_len; };
struct cfg80211_tid_cfg { bool config_override; u8 tids; u64 mask; enum nl80211_tid_config noack; u8 retry_long,
                          retry_short; enum nl80211_tid_config ampdu, rtscts, amsdu; u32 txrate_type; };
struct cfg80211_tid_config { const u8* peer; u32 n_tid_conf; struct cfg80211_tid_cfg tid_conf[]; };
struct ieee80211_vif_chanctx_switch { struct ieee80211_vif* vif; struct ieee80211_bss_conf* link_conf;
                                      struct ieee80211_chanctx_conf *old_ctx, *new_ctx; };
struct ieee80211_channel_switch { u64 timestamp; u32 device_timestamp; bool block_tx; struct cfg80211_chan_def chandef;
                                  u8 count, link_id; u32 delay; };
struct ieee80211_regdomain;
struct ieee80211_prep_tx_info;
struct survey_info { struct ieee80211_channel* channel; u64 time, time_busy, time_ext_busy, time_rx, time_tx, time_scan,
                     time_bss_rx; u32 filled; s8 noise; };
#define SURVEY_INFO_NOISE_DBM BIT(0)
#define SURVEY_INFO_IN_USE BIT(1)
#define SURVEY_INFO_TIME BIT(2)
#define SURVEY_INFO_TIME_BUSY BIT(3)
#define cfg80211_ssid_eq(a, b) ((a)->ssid_len == (b)->ssid_len && !memcmp((a)->ssid, (b)->ssid, (a)->ssid_len))
#define cfg80211_get_ies_channel_number(ie, ielen, band) (-1)
#define cfg80211_channel_is_psc(c) false
#define cfg80211_bss_iter(w, chandef, it, data) ((void)0)   /* no scan results: no other BSS to tolerate */
#define get_random_mask_addr(buf, addr, mask) ether_addr_copy(buf, addr)
#define ieee80211_scan_completed(hw, info) ((void)0)
#define ieee80211_ready_on_channel(hw) ((void)0)
#define ieee80211_remain_on_channel_expired(hw) ((void)0)
#define ieee80211_nullfunc_get(hw, vif, link_id, qos_ok) ((struct sk_buff*)0)
#define ieee80211_pspoll_get(hw, vif) ((struct sk_buff*)0)
#define ieee80211_probereq_get(hw, src, ssid, ssid_len, tailroom) ((struct sk_buff*)0)
#define ieee80211_proberesp_get(hw, vif) ((struct sk_buff*)0)
#define ieee80211_register_hw(hw) 0   /* rtw89_glue.c drives rtw89_ops itself */
#define ieee80211_unregister_hw(hw) ((void)0)
#define ieee80211_restart_hw(hw) ((void)0)
#define ieee80211_stop(hw) ((void)0)
#define ieee80211_emulate_add_chanctx 0
#define ieee80211_emulate_remove_chanctx 0
#define ieee80211_emulate_change_chanctx 0
#define ieee80211_emulate_switch_vif_chanctx 0
u32 cfg80211_calculate_bitrate(struct rate_info* r);
void cfg80211_chandef_create(struct cfg80211_chan_def* c, struct ieee80211_channel* chan, enum nl80211_channel_type t);

/* linux/average.h: an exponentially weighted moving average, as the kernel's */
#define DECLARE_EWMA(name, _precision, _weight_rcp)                                                                   \
    struct ewma_##name { unsigned long internal; };                                                                 \
    static __inline void ewma_##name##_init(struct ewma_##name* e) { e->internal = 0; }                              \
    static __inline unsigned long ewma_##name##_read(struct ewma_##name* e) { return e->internal >> (_precision); }  \
    static __inline void ewma_##name##_add(struct ewma_##name* e, unsigned long val)                                 \
    {                                                                                                               \
        unsigned long in = e->internal, w = ilog2(_weight_rcp), p = _precision;                                     \
        e->internal = in ? (((in << w) - in) + (val << p)) >> w : (val << p);                                       \
    }

/* the driver's entry points as mac80211 calls them: typed for those rtw89_glue.c calls, the rest kept as pointers */
struct ieee80211_ops {
    void (*tx)(struct ieee80211_hw* hw, struct ieee80211_tx_control* control, struct sk_buff* skb);
    void (*wake_tx_queue)(struct ieee80211_hw* hw, struct ieee80211_txq* txq);
    int (*start)(struct ieee80211_hw* hw);
    void (*stop)(struct ieee80211_hw* hw, bool suspend);
    int (*config)(struct ieee80211_hw* hw, int radio_idx, u32 changed);
    int (*add_interface)(struct ieee80211_hw* hw, struct ieee80211_vif* vif);
    const void* change_interface;
    void (*remove_interface)(struct ieee80211_hw* hw, struct ieee80211_vif* vif);
    void (*configure_filter)(struct ieee80211_hw* hw, unsigned changed_flags, unsigned* total_flags, u64 multicast);
    void (*vif_cfg_changed)(struct ieee80211_hw* hw, struct ieee80211_vif* vif, u64 changed);
    void (*link_info_changed)(struct ieee80211_hw* hw, struct ieee80211_vif* vif, struct ieee80211_bss_conf* info,
                              u64 changed);
    int (*start_ap)(struct ieee80211_hw* hw, struct ieee80211_vif* vif, struct ieee80211_bss_conf* link_conf);
    void (*stop_ap)(struct ieee80211_hw* hw, struct ieee80211_vif* vif, struct ieee80211_bss_conf* link_conf);
    int (*set_tim)(struct ieee80211_hw* hw, struct ieee80211_sta* sta, bool set);
    int (*conf_tx)(struct ieee80211_hw* hw, struct ieee80211_vif* vif, unsigned link_id, u16 ac,
                   const struct ieee80211_tx_queue_params* params);
    int (*sta_state)(struct ieee80211_hw* hw, struct ieee80211_vif* vif, struct ieee80211_sta* sta,
                     enum ieee80211_sta_state old_state, enum ieee80211_sta_state new_state);
    const void *set_key, *ampdu_action, *get_survey, *set_rts_threshold, *sta_statistics, *flush, *set_bitrate_mask,
               *set_antenna, *get_antenna, *sw_scan_start, *sw_scan_complete, *reconfig_complete, *hw_scan,
               *cancel_hw_scan;
    int (*add_chanctx)(struct ieee80211_hw* hw, struct ieee80211_chanctx_conf* ctx);
    void (*remove_chanctx)(struct ieee80211_hw* hw, struct ieee80211_chanctx_conf* ctx);
    void (*change_chanctx)(struct ieee80211_hw* hw, struct ieee80211_chanctx_conf* ctx, u32 changed);
    int (*assign_vif_chanctx)(struct ieee80211_hw* hw, struct ieee80211_vif* vif, struct ieee80211_bss_conf* link_conf,
                              struct ieee80211_chanctx_conf* ctx);
    void (*unassign_vif_chanctx)(struct ieee80211_hw* hw, struct ieee80211_vif* vif,
                                 struct ieee80211_bss_conf* link_conf, struct ieee80211_chanctx_conf* ctx);
    const void *switch_vif_chanctx, *channel_switch_beacon, *remain_on_channel, *cancel_remain_on_channel,
               *set_sar_specs, *link_sta_rc_update, *set_tid_config, *can_activate_links, *change_vif_links,
               *change_sta_links, *suspend, *resume, *set_wakeup, *set_rekey_data, *rfkill_poll;
};

/* what rtw89's compiled files call in mac80211 (rtw89_glue.c) */
struct ieee80211_hw* ieee80211_alloc_hw(size_t priv_len, const struct ieee80211_ops* ops);
void ieee80211_free_hw(struct ieee80211_hw* hw);
struct sk_buff* ieee80211_beacon_get_tim(struct ieee80211_hw* hw, struct ieee80211_vif* vif, u16* tim_offset,
                                         u16* tim_length, unsigned link_id);
struct ieee80211_sta* ieee80211_find_sta(struct ieee80211_vif* vif, const u8* addr);
#define ieee80211_find_sta_by_ifaddr(hw, addr, localaddr) ieee80211_find_sta(0, addr)
int ieee80211_channel_to_frequency(int chan, enum nl80211_band band);
#define ieee80211_queue_work(hw, w) rtw88_queue_work(w, 0)
#define ieee80211_queue_delayed_work(hw, d, delay) rtw88_queue_work(&(d)->work, delay)
void ieee80211_iterate_active_interfaces_atomic(struct ieee80211_hw* hw, u32 flags,
                                                void (*it)(void* data, u8* mac, struct ieee80211_vif* vif),
                                                void* data);
#define ieee80211_iterate_active_interfaces_mtx ieee80211_iterate_active_interfaces_atomic
#define ieee80211_iterate_interfaces ieee80211_iterate_active_interfaces_atomic
void ieee80211_iterate_stations_atomic(struct ieee80211_hw* hw, void (*it)(void* data, struct ieee80211_sta* sta),
                                       void* data);
#define ieee80211_iterate_stations_mtx ieee80211_iterate_stations_atomic
/* mac80211's station loop: the one station (rtw89_glue.c) */
struct ieee80211_sta* rtw89_the_sta(struct ieee80211_hw* hw);
#define for_each_station(sta, hw) for ((sta) = rtw89_the_sta(hw); (sta); (sta) = 0)

#endif
