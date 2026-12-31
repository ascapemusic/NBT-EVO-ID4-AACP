/* nbt_wifi: the network side of kcompat.h for Linux 7.4's mt76 (2026-12-21): Ethernet, a small sk_buff
 * (linear: fragments are copied in), pages and page pools (malloc), the dummy net_device and NAPI, USB (over wifi_usb's
 * pipes, mt76_glue.c), and of nl80211 / ieee80211 / cfg80211 / mac80211 what mt76's compiled files use. mac80211.h's and
 * nl80211.h's types are Linux's own (the regions marked "generated": comments, includes and the inline functions mt76
 * does not reach taken out); the calls mac80211 would make are mt76_glue.c's.
 * SPDX-License-Identifier: GPL-2.0-only (mac80211.h's parts), BSD-3-Clause-Clear (the rest, as mt76)
 */
#ifndef NBT_MT76_KCOMPAT_MAC80211_H
#define NBT_MT76_KCOMPAT_MAC80211_H
#pragma GCC system_header

/* ---- linux/if_ether.h, etherdevice.h ---- */
#define ETH_ALEN 6
#define ETH_HLEN 14
#define ETH_TLEN 2
#define ETH_ZLEN 60
#define ETH_DATA_LEN 1500
#define ETH_FRAME_LEN 1514
#define ETH_FCS_LEN 4
#define ETH_P_IP 0x0800
#define ETH_P_ARP 0x0806
#define ETH_P_AARP 0x80F3
#define ETH_P_IPX 0x8137
#define ETH_P_8021Q 0x8100
#define ETH_P_8021AD 0x88A8
#define ETH_P_IPV6 0x86DD
#define ETH_P_PAE 0x888E
#define ETH_P_TDLS 0x890D
#define ETH_P_80221 0x8917
#define ETH_P_802_3 0x0001
#define ETH_P_802_2 0x0004
#define ETH_P_802_3_MIN 0x0600
#define ETH_GSTRING_LEN 32
#define ETH_SS_STATS 1
#define VLAN_HLEN 4
#define VLAN_PRIO_MASK 0xe000
#define VLAN_PRIO_SHIFT 13
struct ethhdr { unsigned char h_dest[ETH_ALEN]; unsigned char h_source[ETH_ALEN]; __be16 h_proto; } __packed;
struct mac_address { u8 addr[ETH_ALEN]; };
struct ethtool_stats { u32 cmd; u32 n_stats; u64 data[0]; };
struct in_addr { __be32 s_addr; };
struct in6_addr { union { u8 u6_addr8[16]; __be16 u6_addr16[8]; __be32 u6_addr32[4]; } in6_u; };
#define s6_addr in6_u.u6_addr8
struct inet6_dev;
struct inet6_ifaddr { struct in6_addr addr; u32 flags; struct list_head if_list; };
#define IFA_F_TENTATIVE 0x40
static inline bool is_zero_ether_addr(const u8* a) { return !(a[0] | a[1] | a[2] | a[3] | a[4] | a[5]); }
static inline bool is_multicast_ether_addr(const u8* a) { return a[0] & 1; }
static inline bool is_broadcast_ether_addr(const u8* a) { return (a[0] & a[1] & a[2] & a[3] & a[4] & a[5]) == 0xff; }
static inline bool is_unicast_ether_addr(const u8* a) { return !is_multicast_ether_addr(a); }
static inline bool is_local_ether_addr(const u8* a) { return a[0] & 2; }
static inline bool is_valid_ether_addr(const u8* a) { return !is_multicast_ether_addr(a) && !is_zero_ether_addr(a); }
static inline bool ether_addr_equal(const u8* a, const u8* b) { return !memcmp(a, b, ETH_ALEN); }
#define ether_addr_equal_unaligned(a, b) ether_addr_equal(a, b)
static inline void ether_addr_copy(u8* d, const u8* s) { memcpy(d, s, ETH_ALEN); }
static inline void eth_broadcast_addr(u8* a) { memset(a, 0xff, ETH_ALEN); }
static inline void eth_zero_addr(u8* a) { memset(a, 0, ETH_ALEN); }
void mt76k_random(void* p, size_t n);
static inline void eth_random_addr(u8* a)
{
    mt76k_random(a, ETH_ALEN);
    a[0] &= 0xfe;
    a[0] |= 0x02;
}
#define get_random_bytes(p, n) mt76k_random(p, n)
static inline u32 get_random_u32(void) { u32 r; mt76k_random(&r, sizeof(r)); return r; }
#define get_random_u8() ((u8)get_random_u32())
#define get_random_u16() ((u16)get_random_u32())
#define prandom_u32_max(n) (get_random_u32() % (n))
#define get_random_u32_below(n) (get_random_u32() % (n))
static inline u64 ether_addr_to_u64(const u8* a)
{
    u64 v = 0;
    int i;
    for (i = 0; i < ETH_ALEN; i++)
        v = v << 8 | a[i];
    return v;
}
static inline void u64_to_ether_addr(u64 v, u8* a)
{
    int i;
    for (i = ETH_ALEN - 1; i >= 0; i--, v >>= 8)
        a[i] = (u8)v;
}
#define ipv6_addr_any(a) 0
static inline void get_random_mask_addr(u8* buf, const u8* addr, const u8* mask)
{
    int i;
    mt76k_random(buf, ETH_ALEN);
    for (i = 0; i < ETH_ALEN; i++)
        buf[i] = (u8)((buf[i] & ~mask[i]) | (addr[i] & mask[i]));
}

/* ---- pages and page pools (mt76_glue.c): a page is one malloc'ed buffer, found again from any pointer into it ---- */
#define PAGE_SHIFT 12
#define PAGE_SIZE (1UL << PAGE_SHIFT)
#define PAGE_MASK (~(PAGE_SIZE - 1))
#define NUMA_NO_NODE (-1)
#define SMP_CACHE_BYTES 64
#define L1_CACHE_BYTES 64
struct page_pool;
struct page { void* addr; unsigned size; int refs; struct page_pool* pp; struct page* next; };
struct page_pool_params { int order; unsigned flags; unsigned pool_size; int nid; struct device* dev; struct napi_struct* napi;
                          enum dma_data_direction dma_dir; unsigned max_len; unsigned offset; struct net_device* netdev;
                          unsigned queue_idx; };
struct page_pool { struct page_pool_params p; };
struct page_pool_stats { u64 x[16]; };
#define PP_FLAG_DMA_MAP 1
#define PP_FLAG_DMA_SYNC_DEV 2
#define PP_FLAG_PAGE_FRAG 4
struct page* mt76k_page_alloc(unsigned size, struct page_pool* pp);
void mt76k_page_put(struct page* pg);
struct page* mt76k_virt_to_page(const void* p);
struct page_pool* mt76k_page_pool_create(const struct page_pool_params* p);
#define page_address(pg) ((pg)->addr)
#define virt_to_head_page(p) mt76k_virt_to_page(p)
#define virt_to_page(p) mt76k_virt_to_page(p)
#define pp_page_to_nmdesc(pg) (pg)
#define page_pool_create(p) mt76k_page_pool_create(p)
#define page_pool_destroy(pp) free(pp)
#define page_pool_alloc_frag(pp, off, size, gfp) (*(off) = 0, mt76k_page_alloc(size, pp))
#define page_pool_dev_alloc_frag(pp, off, size) (*(off) = 0, mt76k_page_alloc(size, pp))
#define page_pool_dev_alloc_pages(pp) mt76k_page_alloc(PAGE_SIZE, pp)
#define page_pool_put_full_page(pp, pg, direct) mt76k_page_put(pg)
#define page_pool_recycle_direct(pp, pg) mt76k_page_put(pg)
#define page_pool_get_stats(pp, s) false
#define page_pool_ethtool_stats_get(d, s) (d)
#define page_pool_ethtool_stats_get_count() 0
#define page_pool_ethtool_stats_get_strings(d) (d)
#define page_pool_get_dma_addr(pg) ((dma_addr_t)0)
#define page_pool_get_dma_dir(pp) DMA_FROM_DEVICE
#define page_pool_dma_sync_for_cpu(pp, pg, off, len) ((void)0)
#define get_order(n) ((n) <= PAGE_SIZE ? 0 : order_base_2(((n) + PAGE_SIZE - 1) >> PAGE_SHIFT))
#define dev_alloc_pages(order) mt76k_page_alloc(PAGE_SIZE << (order), 0)
#define alloc_pages(gfp, order) mt76k_page_alloc(PAGE_SIZE << (order), 0)
#define alloc_page(gfp) mt76k_page_alloc(PAGE_SIZE, 0)
#define dev_alloc_page() mt76k_page_alloc(PAGE_SIZE, 0)
#define put_page(pg) mt76k_page_put(pg)
#define __free_pages(pg, order) mt76k_page_put(pg)
#define __free_page(pg) mt76k_page_put(pg)
#define get_page(pg) ((pg)->refs++)
#define page_ref_count(pg) ((pg)->refs)
#define free_page(a) mt76k_page_put(mt76k_virt_to_page((void*)(a)))
#define __get_free_page(gfp) ((unsigned long)mt76k_page_alloc(PAGE_SIZE, 0)->addr)
#define skb_free_frag(p) mt76k_page_put(mt76k_virt_to_page(p))
#define page_frag_free(p) mt76k_page_put(mt76k_virt_to_page(p))
struct scatterlist { struct page* pg; unsigned offset, length; dma_addr_t dma_address; unsigned dma_length; };
struct sg_table { struct scatterlist* sgl; unsigned nents, orig_nents; };
#define sg_init_table(sg, n) memset(sg, 0, sizeof(struct scatterlist) * (n))
#define sg_init_marker(sg, n) ((void)0)
#define sg_set_page(sg, p, len, off) ((sg)->pg = (p), (sg)->length = (len), (sg)->offset = (off))
#define sg_page(sg) ((sg)->pg)
#define sg_virt(sg) ((void*)((char*)(sg)->pg->addr + (sg)->offset))
#define sg_set_buf(sg, buf, len) sg_set_page(sg, mt76k_virt_to_page(buf), len, (unsigned)((char*)(buf) - (char*)mt76k_virt_to_page(buf)->addr))
#define sg_mark_end(sg) ((void)0)
#define sg_dma_address(sg) ((sg)->dma_address)
#define sg_dma_len(sg) ((sg)->dma_length)
#define sg_next(sg) ((sg) + 1)
#define for_each_sg(sgl, sg, n, i) for ((i) = 0, (sg) = (sgl); (i) < (n); (i)++, (sg)++)
#define sg_alloc_table(t, n, f) (((t)->sgl = calloc(n, sizeof(struct scatterlist))) ? ((t)->nents = (t)->orig_nents = (n), 0) : -ENOMEM)
#define sg_free_table(t) free((t)->sgl)

/* ---- linux/skbuff.h: linear buffers (head .. end); fragments added are copied in (mt76_glue.c) ---- */
struct sk_buff;
struct net_device;
struct skb_frag { struct page* pg; unsigned offset, len; };
typedef struct skb_frag skb_frag_t;
#define MAX_SKB_FRAGS 17
struct skb_shared_info { u8 nr_frags; u8 tx_flags; unsigned short gso_size, gso_segs, gso_type; struct sk_buff* frag_list;
                         skb_frag_t frags[MAX_SKB_FRAGS]; };
struct sk_buff_list { struct sk_buff *next, *prev; };
struct sk_buff {
    union {
        struct {
            struct sk_buff *next, *prev;
            union { struct net_device* dev; unsigned long dev_scratch; };
        };
        struct list_head list;
    };
    struct sock* sk;
    ktime_t tstamp;
    char cb[48] __aligned(8);
    unsigned int len, data_len;
    u16 mac_len, hdr_len, queue_mapping;
    u8 cloned : 1, nohdr : 1, fclone : 2, peeked : 1, head_frag : 1, pfmemalloc : 1, pp_recycle : 1;
    u8 pkt_type : 3, ignore_df : 1, dst_pending_confirm : 1, ip_summed : 2, ooo_okay : 1;
    u8 l4_hash : 1, sw_hash : 1, wifi_acked_valid : 1, wifi_acked : 1, no_fcs : 1, encapsulation : 1, encap_hdr_csum : 1;
    u32 priority;
    int skb_iif;
    u32 hash;
    u16 vlan_proto, vlan_tci;
    u32 mark;
    __be16 protocol;
    u16 transport_header, network_header, mac_header;
    unsigned char *tail_ptr, *end_ptr, *head, *data;
    unsigned int truesize;
    atomic_t users;
    struct skb_shared_info shinfo;
    struct page* pool_page;   /* build_skb: the page pool buffer it is */
    unsigned cap;              /* head .. end */
};
struct sock { int x; };
struct sk_buff_head {
    union {
        struct { struct sk_buff *next, *prev; };
        struct sk_buff_list list;
    };
    u32 qlen;
    spinlock_t lock;
};
#define CHECKSUM_NONE 0
#define CHECKSUM_UNNECESSARY 1
#define CHECKSUM_COMPLETE 2
#define CHECKSUM_PARTIAL 3
#define SKB_DATA_ALIGN(x) ALIGN(x, SMP_CACHE_BYTES)
#define SKB_WITH_OVERHEAD(x) ((x) - SKB_DATA_ALIGN(sizeof(struct skb_shared_info)))
#define SKB_TRUESIZE(x) ((x) + SKB_DATA_ALIGN(sizeof(struct sk_buff)))
#define NET_SKB_PAD 64
#define NET_IP_ALIGN 0
struct sk_buff* mt76k_alloc_skb(unsigned size);
struct sk_buff* mt76k_build_skb(void* data, unsigned size);
void mt76k_kfree_skb(struct sk_buff* skb);
int mt76k_skb_grow(struct sk_buff* skb, unsigned head, unsigned tail);   /* room at both ends: 0, -ENOMEM */
struct sk_buff* mt76k_skb_copy(const struct sk_buff* skb, unsigned head, unsigned tail);
void mt76k_skb_add_rx_frag(struct sk_buff* skb, struct page* pg, unsigned off, unsigned size);
#define skb_shinfo(skb) (&(skb)->shinfo)
#define skb_end_pointer(skb) ((skb)->end_ptr)
#define skb_tail_pointer(skb) ((skb)->tail_ptr)
#define skb_headroom(skb) ((unsigned)((skb)->data - (skb)->head))
#define skb_tailroom(skb) ((int)((skb)->end_ptr - (skb)->tail_ptr))
#define skb_availroom(skb) skb_tailroom(skb)
#define skb_headlen(skb) ((skb)->len - (skb)->data_len)
#define skb_is_nonlinear(skb) ((skb)->data_len != 0)
#define skb_linearize(skb) 0
#define skb_cloned(skb) 0
#define skb_header_cloned(skb) 0
#define skb_shared(skb) 0
#define skb_has_frag_list(skb) ((skb)->shinfo.frag_list != 0)
#define skb_walk_frags(skb, iter) for (iter = skb_shinfo(skb)->frag_list; iter; iter = iter->next)
#define skb_frag_size(f) ((f)->len)
#define skb_frag_address(f) ((char*)(f)->pg->addr + (f)->offset)
#define skb_frag_page(f) ((f)->pg)
#define skb_frag_off(f) ((f)->offset)
static inline struct sk_buff* alloc_skb(unsigned size, gfp_t f) { (void)f; return mt76k_alloc_skb(size); }
#define dev_alloc_skb(n) mt76k_alloc_skb(n)
#define __dev_alloc_skb(n, f) mt76k_alloc_skb(n)
#define netdev_alloc_skb(d, n) mt76k_alloc_skb(n)
#define napi_alloc_skb(napi, n) mt76k_alloc_skb(n)
#define build_skb(data, size) mt76k_build_skb(data, size)
#define napi_build_skb(data, size) mt76k_build_skb(data, size)
#define kfree_skb(skb) mt76k_kfree_skb(skb)
#define kfree_skb_reason(skb, r) mt76k_kfree_skb(skb)
#define consume_skb(skb) mt76k_kfree_skb(skb)
#define dev_kfree_skb(skb) mt76k_kfree_skb(skb)
#define dev_kfree_skb_any(skb) mt76k_kfree_skb(skb)
#define dev_kfree_skb_irq(skb) mt76k_kfree_skb(skb)
#define dev_consume_skb_any(skb) mt76k_kfree_skb(skb)
#define napi_consume_skb(skb, b) mt76k_kfree_skb(skb)
#define skb_mark_for_recycle(skb) ((void)0)
#define skb_get(skb) (atomic_inc(&(skb)->users), (skb))
#define skb_copy(skb, f) mt76k_skb_copy(skb, 0, 0)
#define skb_copy_expand(skb, h, t, f) mt76k_skb_copy(skb, h, t)
#define skb_clone(skb, f) mt76k_skb_copy(skb, 0, 0)
#define pskb_copy(skb, f) mt76k_skb_copy(skb, 0, 0)
#define pskb_expand_head(skb, h, t, f) mt76k_skb_grow(skb, h, t)
static inline void* skb_put(struct sk_buff* skb, unsigned n)
{
    unsigned char* t = skb->tail_ptr;
    if ((int)n > skb_tailroom(skb) && mt76k_skb_grow(skb, 0, n))
        abort();
    t = skb->tail_ptr;
    skb->tail_ptr += n;
    skb->len += n;
    return t;
}
#define __skb_put(skb, n) skb_put(skb, n)
static inline void* skb_put_data(struct sk_buff* skb, const void* d, unsigned n) { void* t = skb_put(skb, n); memcpy(t, d, n); return t; }
#define __skb_put_data(skb, d, n) skb_put_data(skb, d, n)
static inline void* skb_put_zero(struct sk_buff* skb, unsigned n) { void* t = skb_put(skb, n); memset(t, 0, n); return t; }
#define __skb_put_zero(skb, n) skb_put_zero(skb, n)
static inline void skb_put_u8(struct sk_buff* skb, u8 v) { *(u8*)skb_put(skb, 1) = v; }
static inline void* skb_push(struct sk_buff* skb, unsigned n)
{
    if (n > skb_headroom(skb) && mt76k_skb_grow(skb, n, 0))
        abort();
    skb->data -= n;
    skb->len += n;
    return skb->data;
}
#define __skb_push(skb, n) skb_push(skb, n)
static inline void* skb_pull(struct sk_buff* skb, unsigned n)
{
    if (n > skb->len)
        return 0;
    skb->len -= n;
    return skb->data += n;
}
#define __skb_pull(skb, n) skb_pull(skb, n)
#define skb_pull_inline(skb, n) skb_pull(skb, n)
#define pskb_may_pull(skb, n) ((n) <= (skb)->len)
#define skb_pull_data(skb, n) ({ void* _d = (skb)->data; skb_pull(skb, n) ? _d : (void*)0; })
static inline void skb_reserve(struct sk_buff* skb, int n)
{
    skb->data += n;
    skb->tail_ptr += n;
}
static inline void skb_trim(struct sk_buff* skb, unsigned n)
{
    if (skb->len > n) {
        skb->len = n;
        skb->tail_ptr = skb->data + n;
    }
}
#define __skb_trim(skb, n) skb_trim(skb, n)
#define pskb_trim(skb, n) (skb_trim(skb, n), 0)
static inline void skb_set_tail_pointer(struct sk_buff* skb, int off) { skb->tail_ptr = skb->data + off; }
static inline void skb_reset_tail_pointer(struct sk_buff* skb) { skb->tail_ptr = skb->data; }
static inline int skb_cow_head(struct sk_buff* skb, unsigned h) { return h > skb_headroom(skb) ? mt76k_skb_grow(skb, h - skb_headroom(skb), 0) : 0; }
static inline int skb_cow(struct sk_buff* skb, unsigned h) { return skb_cow_head(skb, h); }
static inline int __skb_pad(struct sk_buff* skb, int pad, bool free_on_error)
{
    (void)free_on_error;
    if (pad <= 0)
        return 0;
    if (pad > skb_tailroom(skb) && mt76k_skb_grow(skb, 0, pad))
        return -ENOMEM;
    memset(skb->tail_ptr, 0, pad);
    return 0;
}
#define skb_pad(skb, pad) __skb_pad(skb, pad, true)
static inline int skb_padto(struct sk_buff* skb, unsigned n) { return skb->len >= n ? 0 : skb_pad(skb, n - skb->len); }
static inline int skb_put_padto(struct sk_buff* skb, unsigned n)
{
    if (skb->len < n) {
        if (skb_pad(skb, n - skb->len))
            return -ENOMEM;
        skb_put(skb, n - skb->len);
    }
    return 0;
}
#define skb_add_rx_frag(skb, i, pg, off, size, truesize) mt76k_skb_add_rx_frag(skb, pg, off, size)
#define skb_coalesce_rx_frag(skb, i, size, truesize) ((void)0)
static inline int skb_copy_bits(const struct sk_buff* skb, int off, void* to, int n)
{
    if (off < 0 || off + n > (int)skb->len)
        return -EFAULT;
    memcpy(to, skb->data + off, n);
    return 0;
}
#define skb_header_pointer(skb, off, n, buf) ((off) + (n) <= (int)(skb)->len ? (void*)((skb)->data + (off)) : (void*)0)
#define skb_set_queue_mapping(skb, q) ((skb)->queue_mapping = (q))
#define skb_get_queue_mapping(skb) ((skb)->queue_mapping)
#define skb_reset_mac_header(skb) ((skb)->mac_header = (u16)((skb)->data - (skb)->head))
#define skb_reset_network_header(skb) ((skb)->network_header = (u16)((skb)->data - (skb)->head))
#define skb_set_network_header(skb, o) ((skb)->network_header = (u16)((skb)->data - (skb)->head + (o)))
#define skb_set_mac_header(skb, o) ((skb)->mac_header = (u16)((skb)->data - (skb)->head + (o)))
#define skb_to_sgvec(skb, sg, off, n) (-EINVAL)
#define skb_mac_header(skb) ((skb)->head + (skb)->mac_header)
#define skb_network_header(skb) ((skb)->head + (skb)->network_header)
#define skb_checksum_none_assert(skb) ((void)0)
#define skb_orphan(skb) ((void)0)
#define skb_dst_drop(skb) ((void)0)
#define skb_list_del_init(skb) (list_del_init(&(skb)->list))
#define skb_mark_not_on_list(skb) ((skb)->next = 0)
#define skb_list_walk_safe(first, skb, nx) for ((skb) = (first), (nx) = (skb) ? (skb)->next : 0; (skb); (skb) = (nx), (nx) = (skb) ? (skb)->next : 0)
#define skb_queue_walk(q, skb) for (skb = (q)->next; skb != (struct sk_buff*)(q); skb = skb->next)
#define skb_queue_walk_safe(q, skb, tmp) for (skb = (q)->next, tmp = skb->next; skb != (struct sk_buff*)(q); skb = tmp, tmp = skb->next)
#define skb_queue_reverse_walk(q, skb) for (skb = (q)->prev; skb != (struct sk_buff*)(q); skb = skb->prev)
static inline void __skb_queue_head_init(struct sk_buff_head* q) { q->prev = q->next = (struct sk_buff*)q; q->qlen = 0; }
#define skb_queue_head_init(q) __skb_queue_head_init(q)
static inline u32 skb_queue_len(const struct sk_buff_head* q) { return q->qlen; }
#define skb_queue_len_lockless(q) skb_queue_len(q)
static inline int skb_queue_empty(const struct sk_buff_head* q) { return q->next == (const struct sk_buff*)q; }
#define skb_queue_empty_lockless(q) skb_queue_empty(q)
static inline struct sk_buff* skb_peek(const struct sk_buff_head* q) { struct sk_buff* s = q->next; return s == (const struct sk_buff*)q ? 0 : s; }
static inline struct sk_buff* skb_peek_tail(const struct sk_buff_head* q) { struct sk_buff* s = q->prev; return s == (const struct sk_buff*)q ? 0 : s; }
static inline struct sk_buff* skb_peek_next(struct sk_buff* skb, const struct sk_buff_head* q) { struct sk_buff* n = skb->next; return n == (const struct sk_buff*)q ? 0 : n; }
static inline bool skb_queue_is_last(const struct sk_buff_head* q, const struct sk_buff* skb) { return skb->next == (const struct sk_buff*)q; }
static inline void __skb_insert(struct sk_buff* n, struct sk_buff* prev, struct sk_buff* next, struct sk_buff_head* q)
{
    n->next = next;
    n->prev = prev;
    next->prev = prev->next = n;
    q->qlen++;
}
static inline void __skb_queue_tail(struct sk_buff_head* q, struct sk_buff* n) { __skb_insert(n, q->prev, (struct sk_buff*)q, q); }
static inline void __skb_queue_head(struct sk_buff_head* q, struct sk_buff* n) { __skb_insert(n, (struct sk_buff*)q, q->next, q); }
#define skb_queue_tail(q, n) __skb_queue_tail(q, n)
#define skb_queue_head(q, n) __skb_queue_head(q, n)
#define __skb_queue_after(q, prev, n) __skb_insert(n, prev, (prev)->next, q)
#define __skb_queue_before(q, next, n) __skb_insert(n, (next)->prev, next, q)
static inline void __skb_unlink(struct sk_buff* skb, struct sk_buff_head* q)
{
    struct sk_buff *n = skb->next, *p = skb->prev;
    q->qlen--;
    skb->next = skb->prev = 0;
    n->prev = p;
    p->next = n;
}
#define skb_unlink(skb, q) __skb_unlink(skb, q)
static inline struct sk_buff* __skb_dequeue(struct sk_buff_head* q)
{
    struct sk_buff* s = skb_peek(q);
    if (s)
        __skb_unlink(s, q);
    return s;
}
#define skb_dequeue(q) __skb_dequeue(q)
static inline struct sk_buff* __skb_dequeue_tail(struct sk_buff_head* q)
{
    struct sk_buff* s = skb_peek_tail(q);
    if (s)
        __skb_unlink(s, q);
    return s;
}
#define skb_dequeue_tail(q) __skb_dequeue_tail(q)
static inline void __skb_queue_purge(struct sk_buff_head* q)
{
    struct sk_buff* s;
    while ((s = __skb_dequeue(q)) != 0)
        kfree_skb(s);
}
#define skb_queue_purge(q) __skb_queue_purge(q)
#define __skb_queue_purge_reason(q, r) __skb_queue_purge(q)
static inline void skb_queue_splice_tail_init(struct sk_buff_head* l, struct sk_buff_head* h)
{
    if (!skb_queue_empty(l)) {
        struct sk_buff *f = l->next, *t = l->prev, *at = (struct sk_buff*)h, *p = h->prev;
        f->prev = p;
        p->next = f;
        t->next = at;
        at->prev = t;
        h->qlen += l->qlen;
        __skb_queue_head_init(l);
    }
}
#define skb_queue_splice_tail(l, h) do { struct sk_buff_head* _l = (l); u32 _n = _l->qlen; skb_queue_splice_tail_init(_l, h); (void)_n; } while (0)
static inline void skb_queue_splice_init(struct sk_buff_head* l, struct sk_buff_head* h)
{
    if (!skb_queue_empty(l)) {
        struct sk_buff *f = l->next, *t = l->prev, *n = h->next;
        f->prev = (struct sk_buff*)h;
        h->next = f;
        t->next = n;
        n->prev = t;
        h->qlen += l->qlen;
        __skb_queue_head_init(l);
    }
}
#define skb_queue_splice(l, h) skb_queue_splice_init(l, h)
#define skb_rbtree_purge(r) ((void)0)
#define skb_tx_timestamp(skb) ((void)0)
#define skb_get_hash(skb) ((skb)->hash)
#define skb_record_rx_queue(skb, q) ((void)0)
#define skb_checksum_help(skb) 0
#define eth_hdr(skb) ((struct ethhdr*)(skb)->data)
#define eth_type_trans(skb, dev) ((skb)->protocol)
#define skb_vlan_tag_present(skb) 0
#define skb_vlan_tag_get(skb) 0
#define skb_frag_list_init(skb) (skb_shinfo(skb)->frag_list = 0)

/* ---- linux/netdevice.h: the dummy net_device NAPI hangs on; a NAPI poll is a work (mt76_glue.c) ---- */
typedef u64 netdev_features_t;
#define NETIF_F_RXCSUM (1ULL << 0)
#define NETIF_F_HW_CSUM (1ULL << 1)
#define NETIF_F_IP_CSUM (1ULL << 2)
#define NETIF_F_IPV6_CSUM (1ULL << 3)
#define NETIF_F_SG (1ULL << 4)
#define IFNAMSIZ 16
#define NAPI_POLL_WEIGHT 64
struct napi_struct;
struct net_device { char name[IFNAMSIZ]; int threaded; struct device dev; netdev_features_t features; void* priv; };
struct napi_struct { struct work_struct w; struct net_device* dev; int (*poll)(struct napi_struct* n, int budget);
                     int weight; bool enabled, scheduled; };
typedef int netdev_tx_t;
#define NETDEV_TX_OK 0
#define NETDEV_TX_BUSY 0x10
struct net_device* mt76k_alloc_netdev(int priv);
void mt76k_napi_fire(struct work_struct* w);
#define alloc_netdev_dummy(priv) mt76k_alloc_netdev(priv)
#define free_netdev(d) free(d)
#define netdev_priv(d) ((d)->priv)
#define init_dummy_netdev(d) ((void)0)
#define dev_net_set(d, n) ((void)0)
#define netif_napi_add(d, n, p) ((n)->dev = (d), (n)->poll = (p), (n)->weight = NAPI_POLL_WEIGHT, INIT_WORK(&(n)->w, mt76k_napi_fire))
#define netif_napi_add_weight(d, n, p, wt) netif_napi_add(d, n, p)
#define netif_napi_add_tx(d, n, p) netif_napi_add(d, n, p)
#define netif_napi_del(n) mt76k_cancel_work(&(n)->w)
#define napi_enable(n) ((n)->enabled = 1)
#define napi_disable(n) ((n)->enabled = 0, mt76k_cancel_work(&(n)->w))
#define napi_schedule(n) ((n)->enabled ? mt76k_queue_work(&(n)->w, 0, 0) : (void)0)
#define napi_schedule_prep(n) ((n)->enabled)
#define __napi_schedule(n) napi_schedule(n)
#define napi_complete(n) true
#define napi_complete_done(n, d) true
#define napi_synchronize(n) ((void)0)
#define napi_gro_receive(n, skb) mt76k_kfree_skb(skb)
#define netif_receive_skb(skb) mt76k_kfree_skb(skb)
#define netif_receive_skb_list(l) ((void)0)
#define netif_rx(skb) mt76k_kfree_skb(skb)
#define dev_set_threaded(d, t) 0
#define netif_running(d) 1
#define netdev_name(d) ((d)->name)
#define rtnl_lock() ((void)0)
#define rtnl_unlock() ((void)0)
#define ASSERT_RTNL() ((void)0)
struct netdev_hw_addr_list { int count; };
#define netdev_hw_addr_list_count(l) ((l)->count)
struct net_device_path_ctx;
struct net_device_path;
enum tc_setup_type { TC_SETUP_NONE };
struct netlink_callback { long args[6]; };
struct nlattr { u16 nla_len, nla_type; };
struct nla_policy { u8 type; u16 len; };
struct genl_info;

/* ---- linux/average.h ---- */
#define DECLARE_EWMA(name, _precision, _weight_rcp)                                                                   \
    struct ewma_##name { unsigned long internal; };                                                                   \
    static inline void ewma_##name##_init(struct ewma_##name* e) { e->internal = 0; }                                \
    static inline unsigned long ewma_##name##_read(struct ewma_##name* e) { return e->internal >> (_precision); }     \
    static inline void ewma_##name##_add(struct ewma_##name* e, unsigned long val)                                    \
    {                                                                                                                 \
        unsigned long internal = READ_ONCE(e->internal);                                                              \
        unsigned long weight_rcp = ilog2(_weight_rcp);                                                                \
        unsigned long precision = _precision;                                                                         \
        WRITE_ONCE(e->internal, internal ? (((internal << weight_rcp) - internal) + (val << precision)) >> weight_rcp \
                                         : (val << precision));                                                       \
    }

/* ---- linux/kfifo.h: mt76x02's tx status fifo (a ring of fixed-size records) ---- */
struct mt76k_kfifo { unsigned in, out, mask, esize; void* data; };
#define DECLARE_KFIFO_PTR(fifo, type) union { struct mt76k_kfifo kfifo; type* type_ptr; } fifo
#define kfifo_alloc(f, size, gfp)                                                                                    \
    ({ (f)->kfifo.esize = sizeof(*(f)->type_ptr); (f)->kfifo.mask = (unsigned)roundup_pow_of_two(size) - 1;          \
       (f)->kfifo.in = (f)->kfifo.out = 0; (f)->kfifo.data = calloc((f)->kfifo.mask + 1, (f)->kfifo.esize);          \
       (f)->kfifo.data ? 0 : -ENOMEM; })
#define kfifo_free(f) (free((f)->kfifo.data), (f)->kfifo.data = 0)
#define kfifo_len(f) ((f)->kfifo.in - (f)->kfifo.out)
#define kfifo_is_empty(f) (kfifo_len(f) == 0)
#define kfifo_is_full(f) (kfifo_len(f) > (f)->kfifo.mask)
#define kfifo_reset(f) ((f)->kfifo.in = (f)->kfifo.out = 0)
#define kfifo_put(f, v)                                                                                              \
    ({ int _ok = !kfifo_is_full(f);                                                                                  \
       if (_ok) { __typeof__(*(f)->type_ptr) _v = (v);                                                               \
                  memcpy((char*)(f)->kfifo.data + ((f)->kfifo.in & (f)->kfifo.mask) * (f)->kfifo.esize, &_v, sizeof(_v)); \
                  (f)->kfifo.in++; }                                                                                 \
       _ok; })
#define kfifo_get(f, p)                                                                                              \
    ({ int _ok = !kfifo_is_empty(f);                                                                                 \
       if (_ok) { memcpy((p), (char*)(f)->kfifo.data + ((f)->kfifo.out & (f)->kfifo.mask) * (f)->kfifo.esize,        \
                         sizeof(*(p))); (f)->kfifo.out++; }                                                          \
       _ok; })

/* ---- tracepoints: none ---- */
#define TP_PROTO(...) __VA_ARGS__
#define TP_ARGS(...) __VA_ARGS__
#define TRACE_EVENT(name, proto, args, tstruct, assign, print) static inline void trace_##name(proto) {}
#define DECLARE_EVENT_CLASS(name, proto, args, tstruct, assign, print)
#define DEFINE_EVENT(template, name, proto, args) static inline void trace_##name(proto) {}
#define TRACE_EVENT_CONDITION(name, proto, args, cond, tstruct, assign, print) static inline void trace_##name(proto) {}

/* ---- linux/usb.h: the stick's interface over wifi_usb's pipes (mt76_glue.c) ---- */
#define USB_DIR_OUT 0
#define USB_DIR_IN 0x80
#define USB_TYPE_MASK (0x03 << 5)
#define USB_TYPE_STANDARD (0x00 << 5)
#define USB_TYPE_CLASS (0x01 << 5)
#define USB_TYPE_VENDOR (0x02 << 5)
#define USB_RECIP_DEVICE 0x00
#define USB_RECIP_INTERFACE 0x01
#define USB_ENDPOINT_NUMBER_MASK 0x0f
#define USB_ENDPOINT_DIR_MASK 0x80
#define USB_ENDPOINT_XFERTYPE_MASK 0x03
#define USB_ENDPOINT_XFER_CONTROL 0
#define USB_ENDPOINT_XFER_ISOC 1
#define USB_ENDPOINT_XFER_BULK 2
#define USB_ENDPOINT_XFER_INT 3
#define USB_CTRL_SET_TIMEOUT 5000
#define USB_CTRL_GET_TIMEOUT 5000
#define URB_SHORT_NOT_OK 0x0001
#define URB_ZERO_PACKET 0x0040
#define URB_NO_TRANSFER_DMA_MAP 0x0004
enum usb_device_speed { USB_SPEED_UNKNOWN = 0, USB_SPEED_LOW, USB_SPEED_FULL, USB_SPEED_HIGH, USB_SPEED_WIRELESS,
                        USB_SPEED_SUPER, USB_SPEED_SUPER_PLUS };
struct usb_endpoint_descriptor { u8 bLength, bDescriptorType, bEndpointAddress, bmAttributes; __le16 wMaxPacketSize;
                                 u8 bInterval, bRefresh, bSynchAddress; } __packed;
struct usb_interface_descriptor { u8 bLength, bDescriptorType, bInterfaceNumber, bAlternateSetting, bNumEndpoints,
                                  bInterfaceClass, bInterfaceSubClass, bInterfaceProtocol, iInterface; } __packed;
struct usb_device_descriptor { u8 bLength, bDescriptorType; __le16 bcdUSB; u8 bDeviceClass, bDeviceSubClass,
                               bDeviceProtocol, bMaxPacketSize0; __le16 idVendor, idProduct, bcdDevice;
                               u8 iManufacturer, iProduct, iSerialNumber, bNumConfigurations; } __packed;
struct usb_host_endpoint { struct usb_endpoint_descriptor desc; };
struct usb_host_interface { struct usb_interface_descriptor desc; struct usb_host_endpoint* endpoint; };
struct usb_bus { unsigned sg_tablesize; bool no_sg_constraint; };
struct usb_device { struct device dev; struct usb_bus* bus; enum usb_device_speed speed; struct usb_device_descriptor descriptor;
                    unsigned ep0_maxpacket; struct wusb* wu; };
struct usb_interface { struct usb_host_interface* altsetting; struct usb_host_interface* cur_altsetting;
                       unsigned num_altsetting; struct device dev; struct usb_device* udev; };
struct usb_device_id { u16 match_flags, idVendor, idProduct, bcdDevice_lo, bcdDevice_hi; u8 bDeviceClass, bDeviceSubClass,
                       bDeviceProtocol, bInterfaceClass, bInterfaceSubClass, bInterfaceProtocol, bInterfaceNumber;
                       kernel_ulong_t driver_info; };
#define USB_DEVICE_ID_MATCH_VENDOR 0x0001
#define USB_DEVICE_ID_MATCH_PRODUCT 0x0002
#define USB_DEVICE_ID_MATCH_DEVICE (USB_DEVICE_ID_MATCH_VENDOR | USB_DEVICE_ID_MATCH_PRODUCT)
#define USB_DEVICE_ID_MATCH_INT_CLASS 0x0080
#define USB_DEVICE_ID_MATCH_INT_SUBCLASS 0x0100
#define USB_DEVICE_ID_MATCH_INT_PROTOCOL 0x0200
#define USB_DEVICE_ID_MATCH_INT_INFO (USB_DEVICE_ID_MATCH_INT_CLASS | USB_DEVICE_ID_MATCH_INT_SUBCLASS | USB_DEVICE_ID_MATCH_INT_PROTOCOL)
#define USB_DEVICE(v, p) .match_flags = USB_DEVICE_ID_MATCH_DEVICE, .idVendor = (v), .idProduct = (p)
#define USB_DEVICE_AND_INTERFACE_INFO(v, p, cl, sc, pr)                                                              \
    .match_flags = USB_DEVICE_ID_MATCH_INT_INFO | USB_DEVICE_ID_MATCH_DEVICE, .idVendor = (v), .idProduct = (p),     \
    .bInterfaceClass = (cl), .bInterfaceSubClass = (sc), .bInterfaceProtocol = (pr)
#define USB_VENDOR_AND_INTERFACE_INFO(v, cl, sc, pr)                                                                 \
    .match_flags = USB_DEVICE_ID_MATCH_INT_INFO | USB_DEVICE_ID_MATCH_VENDOR, .idVendor = (v),                        \
    .bInterfaceClass = (cl), .bInterfaceSubClass = (sc), .bInterfaceProtocol = (pr)
typedef struct { int event; } pm_message_t;
struct usb_driver { const char* name; int (*probe)(struct usb_interface* i, const struct usb_device_id* id);
                    void (*disconnect)(struct usb_interface* i); int (*suspend)(struct usb_interface* i, pm_message_t m);
                    int (*resume)(struct usb_interface* i); int (*reset_resume)(struct usb_interface* i);
                    const struct usb_device_id* id_table; unsigned soft_unbind : 1, disable_hub_initiated_lpm : 1,
                    supports_autosuspend : 1; };
/* module_usb_driver: the driver, for the glue to find (mt76k_<name>) */
#undef module_usb_driver
#define module_usb_driver(d) struct usb_driver* mt76k_##d = &d
struct urb;
typedef void (*usb_complete_t)(struct urb* u);
struct urb { struct usb_device* dev; unsigned pipe; int status; unsigned transfer_flags; void* transfer_buffer;
             u32 transfer_buffer_length, actual_length; struct scatterlist* sg; int num_sgs; void* context;
             usb_complete_t complete; atomic_t reject; int queued; struct urb* qnext; bool alloced; };
#define PIPE_CONTROL 2u
#define PIPE_BULK 3u
#define mt76k_pipe(type, ep, in) (((type) << 30) | ((unsigned)(ep) << 15) | ((in) ? USB_DIR_IN : 0))
#define usb_sndbulkpipe(d, ep) mt76k_pipe(PIPE_BULK, ep, 0)
#define usb_rcvbulkpipe(d, ep) mt76k_pipe(PIPE_BULK, ep, 1)
#define usb_sndctrlpipe(d, ep) mt76k_pipe(PIPE_CONTROL, ep, 0)
#define usb_rcvctrlpipe(d, ep) mt76k_pipe(PIPE_CONTROL, ep, 1)
#define usb_pipein(p) (((p) & USB_DIR_IN) != 0)
#define usb_pipeout(p) (!usb_pipein(p))
#define usb_pipeendpoint(p) (((p) >> 15) & 0xf)
#define usb_pipetype(p) (((p) >> 30) & 3)
#define usb_urb_dir_in(u) usb_pipein((u)->pipe)
#define usb_urb_dir_out(u) usb_pipeout((u)->pipe)
#define usb_endpoint_num(e) ((e)->bEndpointAddress & USB_ENDPOINT_NUMBER_MASK)
#define usb_endpoint_dir_in(e) (((e)->bEndpointAddress & USB_ENDPOINT_DIR_MASK) == USB_DIR_IN)
#define usb_endpoint_dir_out(e) (!usb_endpoint_dir_in(e))
#define usb_endpoint_type(e) ((e)->bmAttributes & USB_ENDPOINT_XFERTYPE_MASK)
#define usb_endpoint_xfer_bulk(e) (usb_endpoint_type(e) == USB_ENDPOINT_XFER_BULK)
#define usb_endpoint_is_bulk_in(e) (usb_endpoint_xfer_bulk(e) && usb_endpoint_dir_in(e))
#define usb_endpoint_is_bulk_out(e) (usb_endpoint_xfer_bulk(e) && usb_endpoint_dir_out(e))
#define usb_endpoint_maxp(e) le16_to_cpu((e)->wMaxPacketSize)
#define interface_to_usbdev(i) ((i)->udev)
#define to_usb_interface(d) container_of(d, struct usb_interface, dev)
#define to_usb_device(d) container_of(d, struct usb_device, dev)
#define usb_get_dev(d) (d)
#define usb_put_dev(d) ((void)0)
#define usb_get_intf(i) (i)
#define usb_put_intf(i) ((void)0)
#define usb_set_intfdata(i, p) dev_set_drvdata(&(i)->dev, p)
#define usb_get_intfdata(i) dev_get_drvdata(&(i)->dev)
#define usb_maxpacket(d, pipe) ((d)->ep0_maxpacket)
#define usb_reset_device(d) 0
#define usb_reset_configuration(d) 0
#define usb_set_interface(d, i, a) 0
#define usb_enable_autosuspend(d) ((void)0)
#define usb_disable_autosuspend(d) ((void)0)
#define usb_autopm_get_interface(i) 0
#define usb_autopm_put_interface(i) ((void)0)
void mt76k_usb_queue_reset(void);
#define usb_queue_reset_device(i) ((void)(i), mt76k_usb_queue_reset())
#define usb_unlink_urb(u) 0
struct urb* mt76k_usb_alloc_urb(void);
void mt76k_usb_free_urb(struct urb* u);
int mt76k_usb_submit_urb(struct urb* u);
void mt76k_usb_kill_urb(struct urb* u);
int mt76k_usb_control_msg(struct usb_device* d, unsigned pipe, u8 req, u8 type, u16 value, u16 index, void* data, u16 n,
                          int timeout);
int mt76k_usb_bulk_msg(struct usb_device* d, unsigned pipe, void* data, int n, int* actual, int timeout);
#define usb_alloc_urb(iso, gfp) mt76k_usb_alloc_urb()
#define usb_free_urb(u) mt76k_usb_free_urb(u)
#define usb_init_urb(u) (memset(u, 0, sizeof(struct urb)))
#define usb_submit_urb(u, gfp) mt76k_usb_submit_urb(u)
#define usb_kill_urb(u) mt76k_usb_kill_urb(u)
#define usb_poison_urb(u) (mt76k_usb_kill_urb(u), atomic_inc(&(u)->reject))
#define usb_unpoison_urb(u) atomic_dec(&(u)->reject)
#define usb_control_msg(d, pipe, req, type, value, index, data, n, timeout) mt76k_usb_control_msg(d, pipe, req, type, value, index, data, n, timeout)
#define usb_bulk_msg(d, pipe, data, n, actual, timeout) mt76k_usb_bulk_msg(d, pipe, data, n, actual, timeout)
static inline void usb_fill_bulk_urb(struct urb* u, struct usb_device* d, unsigned pipe, void* buf, int n,
                                     usb_complete_t complete, void* context)
{
    u->dev = d;
    u->pipe = pipe;
    u->transfer_buffer = buf;
    u->transfer_buffer_length = (u32)n;
    u->complete = complete;
    u->context = context;
}
#define usb_register(d) 0
#define usb_deregister(d) ((void)0)

/* ==== BEGIN nl80211.h (generated) ==== */
#ifndef __LINUX_NL80211_H
#define __LINUX_NL80211_H
#define NL80211_GENL_NAME "nl80211"
#define NL80211_MULTICAST_GROUP_CONFIG		"config"
#define NL80211_MULTICAST_GROUP_SCAN		"scan"
#define NL80211_MULTICAST_GROUP_REG		"regulatory"
#define NL80211_MULTICAST_GROUP_MLME		"mlme"
#define NL80211_MULTICAST_GROUP_VENDOR		"vendor"
#define NL80211_MULTICAST_GROUP_NAN		"nan"
#define NL80211_MULTICAST_GROUP_TESTMODE	"testmode"
#define NL80211_EDMG_BW_CONFIG_MIN	4
#define NL80211_EDMG_BW_CONFIG_MAX	15
#define NL80211_EDMG_CHANNELS_MIN	1
#define NL80211_EDMG_CHANNELS_MAX	0x3c  
enum nl80211_commands {
	NL80211_CMD_UNSPEC,
	NL80211_CMD_GET_WIPHY,		 
	NL80211_CMD_SET_WIPHY,
	NL80211_CMD_NEW_WIPHY,
	NL80211_CMD_DEL_WIPHY,
	NL80211_CMD_GET_INTERFACE,	 
	NL80211_CMD_SET_INTERFACE,
	NL80211_CMD_NEW_INTERFACE,
	NL80211_CMD_DEL_INTERFACE,
	NL80211_CMD_GET_KEY,
	NL80211_CMD_SET_KEY,
	NL80211_CMD_NEW_KEY,
	NL80211_CMD_DEL_KEY,
	NL80211_CMD_GET_BEACON,
	NL80211_CMD_SET_BEACON,
	NL80211_CMD_START_AP,
	NL80211_CMD_NEW_BEACON = NL80211_CMD_START_AP,
	NL80211_CMD_STOP_AP,
	NL80211_CMD_DEL_BEACON = NL80211_CMD_STOP_AP,
	NL80211_CMD_GET_STATION,
	NL80211_CMD_SET_STATION,
	NL80211_CMD_NEW_STATION,
	NL80211_CMD_DEL_STATION,
	NL80211_CMD_GET_MPATH,
	NL80211_CMD_SET_MPATH,
	NL80211_CMD_NEW_MPATH,
	NL80211_CMD_DEL_MPATH,
	NL80211_CMD_SET_BSS,
	NL80211_CMD_SET_REG,
	NL80211_CMD_REQ_SET_REG,
	NL80211_CMD_GET_MESH_CONFIG,
	NL80211_CMD_SET_MESH_CONFIG,
	NL80211_CMD_SET_MGMT_EXTRA_IE  ,
	NL80211_CMD_GET_REG,
	NL80211_CMD_GET_SCAN,
	NL80211_CMD_TRIGGER_SCAN,
	NL80211_CMD_NEW_SCAN_RESULTS,
	NL80211_CMD_SCAN_ABORTED,
	NL80211_CMD_REG_CHANGE,
	NL80211_CMD_AUTHENTICATE,
	NL80211_CMD_ASSOCIATE,
	NL80211_CMD_DEAUTHENTICATE,
	NL80211_CMD_DISASSOCIATE,
	NL80211_CMD_MICHAEL_MIC_FAILURE,
	NL80211_CMD_REG_BEACON_HINT,
	NL80211_CMD_JOIN_IBSS,
	NL80211_CMD_LEAVE_IBSS,
	NL80211_CMD_TESTMODE,
	NL80211_CMD_CONNECT,
	NL80211_CMD_ROAM,
	NL80211_CMD_DISCONNECT,
	NL80211_CMD_SET_WIPHY_NETNS,
	NL80211_CMD_GET_SURVEY,
	NL80211_CMD_NEW_SURVEY_RESULTS,
	NL80211_CMD_SET_PMKSA,
	NL80211_CMD_DEL_PMKSA,
	NL80211_CMD_FLUSH_PMKSA,
	NL80211_CMD_REMAIN_ON_CHANNEL,
	NL80211_CMD_CANCEL_REMAIN_ON_CHANNEL,
	NL80211_CMD_SET_TX_BITRATE_MASK,
	NL80211_CMD_REGISTER_FRAME,
	NL80211_CMD_REGISTER_ACTION = NL80211_CMD_REGISTER_FRAME,
	NL80211_CMD_FRAME,
	NL80211_CMD_ACTION = NL80211_CMD_FRAME,
	NL80211_CMD_FRAME_TX_STATUS,
	NL80211_CMD_ACTION_TX_STATUS = NL80211_CMD_FRAME_TX_STATUS,
	NL80211_CMD_SET_POWER_SAVE,
	NL80211_CMD_GET_POWER_SAVE,
	NL80211_CMD_SET_CQM,
	NL80211_CMD_NOTIFY_CQM,
	NL80211_CMD_SET_CHANNEL,
	NL80211_CMD_SET_WDS_PEER,
	NL80211_CMD_FRAME_WAIT_CANCEL,
	NL80211_CMD_JOIN_MESH,
	NL80211_CMD_LEAVE_MESH,
	NL80211_CMD_UNPROT_DEAUTHENTICATE,
	NL80211_CMD_UNPROT_DISASSOCIATE,
	NL80211_CMD_NEW_PEER_CANDIDATE,
	NL80211_CMD_GET_WOWLAN,
	NL80211_CMD_SET_WOWLAN,
	NL80211_CMD_START_SCHED_SCAN,
	NL80211_CMD_STOP_SCHED_SCAN,
	NL80211_CMD_SCHED_SCAN_RESULTS,
	NL80211_CMD_SCHED_SCAN_STOPPED,
	NL80211_CMD_SET_REKEY_OFFLOAD,
	NL80211_CMD_PMKSA_CANDIDATE,
	NL80211_CMD_TDLS_OPER,
	NL80211_CMD_TDLS_MGMT,
	NL80211_CMD_UNEXPECTED_FRAME,
	NL80211_CMD_PROBE_CLIENT,
	NL80211_CMD_REGISTER_BEACONS,
	NL80211_CMD_UNEXPECTED_4ADDR_FRAME,
	NL80211_CMD_SET_NOACK_MAP,
	NL80211_CMD_CH_SWITCH_NOTIFY,
	NL80211_CMD_START_P2P_DEVICE,
	NL80211_CMD_STOP_P2P_DEVICE,
	NL80211_CMD_CONN_FAILED,
	NL80211_CMD_SET_MCAST_RATE,
	NL80211_CMD_SET_MAC_ACL,
	NL80211_CMD_RADAR_DETECT,
	NL80211_CMD_GET_PROTOCOL_FEATURES,
	NL80211_CMD_UPDATE_FT_IES,
	NL80211_CMD_FT_EVENT,
	NL80211_CMD_CRIT_PROTOCOL_START,
	NL80211_CMD_CRIT_PROTOCOL_STOP,
	NL80211_CMD_GET_COALESCE,
	NL80211_CMD_SET_COALESCE,
	NL80211_CMD_CHANNEL_SWITCH,
	NL80211_CMD_VENDOR,
	NL80211_CMD_SET_QOS_MAP,
	NL80211_CMD_ADD_TX_TS,
	NL80211_CMD_DEL_TX_TS,
	NL80211_CMD_GET_MPP,
	NL80211_CMD_JOIN_OCB,
	NL80211_CMD_LEAVE_OCB,
	NL80211_CMD_CH_SWITCH_STARTED_NOTIFY,
	NL80211_CMD_TDLS_CHANNEL_SWITCH,
	NL80211_CMD_TDLS_CANCEL_CHANNEL_SWITCH,
	NL80211_CMD_WIPHY_REG_CHANGE,
	NL80211_CMD_ABORT_SCAN,
	NL80211_CMD_START_NAN,
	NL80211_CMD_STOP_NAN,
	NL80211_CMD_ADD_NAN_FUNCTION,
	NL80211_CMD_DEL_NAN_FUNCTION,
	NL80211_CMD_CHANGE_NAN_CONFIG,
	NL80211_CMD_NAN_MATCH,
	NL80211_CMD_SET_MULTICAST_TO_UNICAST,
	NL80211_CMD_UPDATE_CONNECT_PARAMS,
	NL80211_CMD_SET_PMK,
	NL80211_CMD_DEL_PMK,
	NL80211_CMD_PORT_AUTHORIZED,
	NL80211_CMD_RELOAD_REGDB,
	NL80211_CMD_EXTERNAL_AUTH,
	NL80211_CMD_STA_OPMODE_CHANGED,
	NL80211_CMD_CONTROL_PORT_FRAME,
	NL80211_CMD_GET_FTM_RESPONDER_STATS,
	NL80211_CMD_PEER_MEASUREMENT_START,
	NL80211_CMD_PEER_MEASUREMENT_RESULT,
	NL80211_CMD_PEER_MEASUREMENT_COMPLETE,
	NL80211_CMD_NOTIFY_RADAR,
	NL80211_CMD_UPDATE_OWE_INFO,
	NL80211_CMD_PROBE_MESH_LINK,
	NL80211_CMD_SET_TID_CONFIG,
	NL80211_CMD_UNPROT_BEACON,
	NL80211_CMD_CONTROL_PORT_FRAME_TX_STATUS,
	NL80211_CMD_SET_SAR_SPECS,
	NL80211_CMD_OBSS_COLOR_COLLISION,
	NL80211_CMD_COLOR_CHANGE_REQUEST,
	NL80211_CMD_COLOR_CHANGE_STARTED,
	NL80211_CMD_COLOR_CHANGE_ABORTED,
	NL80211_CMD_COLOR_CHANGE_COMPLETED,
	NL80211_CMD_SET_FILS_AAD,
	NL80211_CMD_ASSOC_COMEBACK,
	NL80211_CMD_ADD_LINK,
	NL80211_CMD_REMOVE_LINK,
	NL80211_CMD_ADD_LINK_STA,
	NL80211_CMD_MODIFY_LINK_STA,
	NL80211_CMD_REMOVE_LINK_STA,
	NL80211_CMD_SET_HW_TIMESTAMP,
	NL80211_CMD_LINKS_REMOVED,
	NL80211_CMD_SET_TID_TO_LINK_MAPPING,
	NL80211_CMD_ASSOC_MLO_RECONF,
	NL80211_CMD_EPCS_CFG,
	NL80211_CMD_NAN_NEXT_DW_NOTIFICATION,
	NL80211_CMD_NAN_CLUSTER_JOINED,
	NL80211_CMD_INCUMBENT_SIGNAL_DETECT,
	NL80211_CMD_NAN_SET_LOCAL_SCHED,
	NL80211_CMD_NAN_SCHED_UPDATE_DONE,
	__NL80211_CMD_AFTER_LAST,
	NL80211_CMD_MAX = __NL80211_CMD_AFTER_LAST - 1
};
#define NL80211_CMD_SET_BSS NL80211_CMD_SET_BSS
#define NL80211_CMD_SET_MGMT_EXTRA_IE NL80211_CMD_SET_MGMT_EXTRA_IE
#define NL80211_CMD_REG_CHANGE NL80211_CMD_REG_CHANGE
#define NL80211_CMD_AUTHENTICATE NL80211_CMD_AUTHENTICATE
#define NL80211_CMD_ASSOCIATE NL80211_CMD_ASSOCIATE
#define NL80211_CMD_DEAUTHENTICATE NL80211_CMD_DEAUTHENTICATE
#define NL80211_CMD_DISASSOCIATE NL80211_CMD_DISASSOCIATE
#define NL80211_CMD_REG_BEACON_HINT NL80211_CMD_REG_BEACON_HINT
#define NL80211_ATTR_FEATURE_FLAGS NL80211_ATTR_FEATURE_FLAGS
#define NL80211_CMD_GET_MESH_PARAMS NL80211_CMD_GET_MESH_CONFIG
#define NL80211_CMD_SET_MESH_PARAMS NL80211_CMD_SET_MESH_CONFIG
#define NL80211_MESH_SETUP_VENDOR_PATH_SEL_IE NL80211_MESH_SETUP_IE
enum nl80211_attrs {
	NL80211_ATTR_UNSPEC,
	NL80211_ATTR_WIPHY,
	NL80211_ATTR_WIPHY_NAME,
	NL80211_ATTR_IFINDEX,
	NL80211_ATTR_IFNAME,
	NL80211_ATTR_IFTYPE,
	NL80211_ATTR_MAC,
	NL80211_ATTR_KEY_DATA,
	NL80211_ATTR_KEY_IDX,
	NL80211_ATTR_KEY_CIPHER,
	NL80211_ATTR_KEY_SEQ,
	NL80211_ATTR_KEY_DEFAULT,
	NL80211_ATTR_BEACON_INTERVAL,
	NL80211_ATTR_DTIM_PERIOD,
	NL80211_ATTR_BEACON_HEAD,
	NL80211_ATTR_BEACON_TAIL,
	NL80211_ATTR_STA_AID,
	NL80211_ATTR_STA_FLAGS,
	NL80211_ATTR_STA_LISTEN_INTERVAL,
	NL80211_ATTR_STA_SUPPORTED_RATES,
	NL80211_ATTR_STA_VLAN,
	NL80211_ATTR_STA_INFO,
	NL80211_ATTR_WIPHY_BANDS,
	NL80211_ATTR_MNTR_FLAGS,
	NL80211_ATTR_MESH_ID,
	NL80211_ATTR_STA_PLINK_ACTION,
	NL80211_ATTR_MPATH_NEXT_HOP,
	NL80211_ATTR_MPATH_INFO,
	NL80211_ATTR_BSS_CTS_PROT,
	NL80211_ATTR_BSS_SHORT_PREAMBLE,
	NL80211_ATTR_BSS_SHORT_SLOT_TIME,
	NL80211_ATTR_HT_CAPABILITY,
	NL80211_ATTR_SUPPORTED_IFTYPES,
	NL80211_ATTR_REG_ALPHA2,
	NL80211_ATTR_REG_RULES,
	NL80211_ATTR_MESH_CONFIG,
	NL80211_ATTR_BSS_BASIC_RATES,
	NL80211_ATTR_WIPHY_TXQ_PARAMS,
	NL80211_ATTR_WIPHY_FREQ,
	NL80211_ATTR_WIPHY_CHANNEL_TYPE,
	NL80211_ATTR_KEY_DEFAULT_MGMT,
	NL80211_ATTR_MGMT_SUBTYPE,
	NL80211_ATTR_IE,
	NL80211_ATTR_MAX_NUM_SCAN_SSIDS,
	NL80211_ATTR_SCAN_FREQUENCIES,
	NL80211_ATTR_SCAN_SSIDS,
	NL80211_ATTR_GENERATION,  
	NL80211_ATTR_BSS,
	NL80211_ATTR_REG_INITIATOR,
	NL80211_ATTR_REG_TYPE,
	NL80211_ATTR_SUPPORTED_COMMANDS,
	NL80211_ATTR_FRAME,
	NL80211_ATTR_SSID,
	NL80211_ATTR_AUTH_TYPE,
	NL80211_ATTR_REASON_CODE,
	NL80211_ATTR_KEY_TYPE,
	NL80211_ATTR_MAX_SCAN_IE_LEN,
	NL80211_ATTR_CIPHER_SUITES,
	NL80211_ATTR_FREQ_BEFORE,
	NL80211_ATTR_FREQ_AFTER,
	NL80211_ATTR_FREQ_FIXED,
	NL80211_ATTR_WIPHY_RETRY_SHORT,
	NL80211_ATTR_WIPHY_RETRY_LONG,
	NL80211_ATTR_WIPHY_FRAG_THRESHOLD,
	NL80211_ATTR_WIPHY_RTS_THRESHOLD,
	NL80211_ATTR_TIMED_OUT,
	NL80211_ATTR_USE_MFP,
	NL80211_ATTR_STA_FLAGS2,
	NL80211_ATTR_CONTROL_PORT,
	NL80211_ATTR_TESTDATA,
	NL80211_ATTR_PRIVACY,
	NL80211_ATTR_DISCONNECTED_BY_AP,
	NL80211_ATTR_STATUS_CODE,
	NL80211_ATTR_CIPHER_SUITES_PAIRWISE,
	NL80211_ATTR_CIPHER_SUITE_GROUP,
	NL80211_ATTR_WPA_VERSIONS,
	NL80211_ATTR_AKM_SUITES,
	NL80211_ATTR_REQ_IE,
	NL80211_ATTR_RESP_IE,
	NL80211_ATTR_PREV_BSSID,
	NL80211_ATTR_KEY,
	NL80211_ATTR_KEYS,
	NL80211_ATTR_PID,
	NL80211_ATTR_4ADDR,
	NL80211_ATTR_SURVEY_INFO,
	NL80211_ATTR_PMKID,
	NL80211_ATTR_MAX_NUM_PMKIDS,
	NL80211_ATTR_DURATION,
	NL80211_ATTR_COOKIE,
	NL80211_ATTR_WIPHY_COVERAGE_CLASS,
	NL80211_ATTR_TX_RATES,
	NL80211_ATTR_FRAME_MATCH,
	NL80211_ATTR_ACK,
	NL80211_ATTR_PS_STATE,
	NL80211_ATTR_CQM,
	NL80211_ATTR_LOCAL_STATE_CHANGE,
	NL80211_ATTR_AP_ISOLATE,
	NL80211_ATTR_WIPHY_TX_POWER_SETTING,
	NL80211_ATTR_WIPHY_TX_POWER_LEVEL,
	NL80211_ATTR_TX_FRAME_TYPES,
	NL80211_ATTR_RX_FRAME_TYPES,
	NL80211_ATTR_FRAME_TYPE,
	NL80211_ATTR_CONTROL_PORT_ETHERTYPE,
	NL80211_ATTR_CONTROL_PORT_NO_ENCRYPT,
	NL80211_ATTR_SUPPORT_IBSS_RSN,
	NL80211_ATTR_WIPHY_ANTENNA_TX,
	NL80211_ATTR_WIPHY_ANTENNA_RX,
	NL80211_ATTR_MCAST_RATE,
	NL80211_ATTR_OFFCHANNEL_TX_OK,
	NL80211_ATTR_BSS_HT_OPMODE,
	NL80211_ATTR_KEY_DEFAULT_TYPES,
	NL80211_ATTR_MAX_REMAIN_ON_CHANNEL_DURATION,
	NL80211_ATTR_MESH_SETUP,
	NL80211_ATTR_WIPHY_ANTENNA_AVAIL_TX,
	NL80211_ATTR_WIPHY_ANTENNA_AVAIL_RX,
	NL80211_ATTR_SUPPORT_MESH_AUTH,
	NL80211_ATTR_STA_PLINK_STATE,
	NL80211_ATTR_WOWLAN_TRIGGERS,
	NL80211_ATTR_WOWLAN_TRIGGERS_SUPPORTED,
	NL80211_ATTR_SCHED_SCAN_INTERVAL,
	NL80211_ATTR_INTERFACE_COMBINATIONS,
	NL80211_ATTR_SOFTWARE_IFTYPES,
	NL80211_ATTR_REKEY_DATA,
	NL80211_ATTR_MAX_NUM_SCHED_SCAN_SSIDS,
	NL80211_ATTR_MAX_SCHED_SCAN_IE_LEN,
	NL80211_ATTR_SCAN_SUPP_RATES,
	NL80211_ATTR_HIDDEN_SSID,
	NL80211_ATTR_IE_PROBE_RESP,
	NL80211_ATTR_IE_ASSOC_RESP,
	NL80211_ATTR_STA_WME,
	NL80211_ATTR_SUPPORT_AP_UAPSD,
	NL80211_ATTR_ROAM_SUPPORT,
	NL80211_ATTR_SCHED_SCAN_MATCH,
	NL80211_ATTR_MAX_MATCH_SETS,
	NL80211_ATTR_PMKSA_CANDIDATE,
	NL80211_ATTR_TX_NO_CCK_RATE,
	NL80211_ATTR_TDLS_ACTION,
	NL80211_ATTR_TDLS_DIALOG_TOKEN,
	NL80211_ATTR_TDLS_OPERATION,
	NL80211_ATTR_TDLS_SUPPORT,
	NL80211_ATTR_TDLS_EXTERNAL_SETUP,
	NL80211_ATTR_DEVICE_AP_SME,
	NL80211_ATTR_DONT_WAIT_FOR_ACK,
	NL80211_ATTR_FEATURE_FLAGS,
	NL80211_ATTR_PROBE_RESP_OFFLOAD,
	NL80211_ATTR_PROBE_RESP,
	NL80211_ATTR_DFS_REGION,
	NL80211_ATTR_DISABLE_HT,
	NL80211_ATTR_HT_CAPABILITY_MASK,
	NL80211_ATTR_NOACK_MAP,
	NL80211_ATTR_INACTIVITY_TIMEOUT,
	NL80211_ATTR_RX_SIGNAL_DBM,
	NL80211_ATTR_BG_SCAN_PERIOD,
	NL80211_ATTR_WDEV,
	NL80211_ATTR_USER_REG_HINT_TYPE,
	NL80211_ATTR_CONN_FAILED_REASON,
	NL80211_ATTR_AUTH_DATA,
	NL80211_ATTR_VHT_CAPABILITY,
	NL80211_ATTR_SCAN_FLAGS,
	NL80211_ATTR_CHANNEL_WIDTH,
	NL80211_ATTR_CENTER_FREQ1,
	NL80211_ATTR_CENTER_FREQ2,
	NL80211_ATTR_P2P_CTWINDOW,
	NL80211_ATTR_P2P_OPPPS,
	NL80211_ATTR_LOCAL_MESH_POWER_MODE,
	NL80211_ATTR_ACL_POLICY,
	NL80211_ATTR_MAC_ADDRS,
	NL80211_ATTR_MAC_ACL_MAX,
	NL80211_ATTR_RADAR_EVENT,
	NL80211_ATTR_EXT_CAPA,
	NL80211_ATTR_EXT_CAPA_MASK,
	NL80211_ATTR_STA_CAPABILITY,
	NL80211_ATTR_STA_EXT_CAPABILITY,
	NL80211_ATTR_PROTOCOL_FEATURES,
	NL80211_ATTR_SPLIT_WIPHY_DUMP,
	NL80211_ATTR_DISABLE_VHT,
	NL80211_ATTR_VHT_CAPABILITY_MASK,
	NL80211_ATTR_MDID,
	NL80211_ATTR_IE_RIC,
	NL80211_ATTR_CRIT_PROT_ID,
	NL80211_ATTR_MAX_CRIT_PROT_DURATION,
	NL80211_ATTR_PEER_AID,
	NL80211_ATTR_COALESCE_RULE,
	NL80211_ATTR_CH_SWITCH_COUNT,
	NL80211_ATTR_CH_SWITCH_BLOCK_TX,
	NL80211_ATTR_CSA_IES,
	NL80211_ATTR_CNTDWN_OFFS_BEACON,
	NL80211_ATTR_CNTDWN_OFFS_PRESP,
	NL80211_ATTR_RXMGMT_FLAGS,
	NL80211_ATTR_STA_SUPPORTED_CHANNELS,
	NL80211_ATTR_STA_SUPPORTED_OPER_CLASSES,
	NL80211_ATTR_HANDLE_DFS,
	NL80211_ATTR_SUPPORT_5_MHZ,
	NL80211_ATTR_SUPPORT_10_MHZ,
	NL80211_ATTR_OPMODE_NOTIF,
	NL80211_ATTR_VENDOR_ID,
	NL80211_ATTR_VENDOR_SUBCMD,
	NL80211_ATTR_VENDOR_DATA,
	NL80211_ATTR_VENDOR_EVENTS,
	NL80211_ATTR_QOS_MAP,
	NL80211_ATTR_MAC_HINT,
	NL80211_ATTR_WIPHY_FREQ_HINT,
	NL80211_ATTR_MAX_AP_ASSOC_STA,
	NL80211_ATTR_TDLS_PEER_CAPABILITY,
	NL80211_ATTR_SOCKET_OWNER,
	NL80211_ATTR_CSA_C_OFFSETS_TX,
	NL80211_ATTR_MAX_CSA_COUNTERS,
	NL80211_ATTR_TDLS_INITIATOR,
	NL80211_ATTR_USE_RRM,
	NL80211_ATTR_WIPHY_DYN_ACK,
	NL80211_ATTR_TSID,
	NL80211_ATTR_USER_PRIO,
	NL80211_ATTR_ADMITTED_TIME,
	NL80211_ATTR_SMPS_MODE,
	NL80211_ATTR_OPER_CLASS,
	NL80211_ATTR_MAC_MASK,
	NL80211_ATTR_WIPHY_SELF_MANAGED_REG,
	NL80211_ATTR_EXT_FEATURES,
	NL80211_ATTR_SURVEY_RADIO_STATS,
	NL80211_ATTR_NETNS_FD,
	NL80211_ATTR_SCHED_SCAN_DELAY,
	NL80211_ATTR_REG_INDOOR,
	NL80211_ATTR_MAX_NUM_SCHED_SCAN_PLANS,
	NL80211_ATTR_MAX_SCAN_PLAN_INTERVAL,
	NL80211_ATTR_MAX_SCAN_PLAN_ITERATIONS,
	NL80211_ATTR_SCHED_SCAN_PLANS,
	NL80211_ATTR_PBSS,
	NL80211_ATTR_BSS_SELECT,
	NL80211_ATTR_STA_SUPPORT_P2P_PS,
	NL80211_ATTR_PAD,
	NL80211_ATTR_IFTYPE_EXT_CAPA,
	NL80211_ATTR_MU_MIMO_GROUP_DATA,
	NL80211_ATTR_MU_MIMO_FOLLOW_MAC_ADDR,
	NL80211_ATTR_SCAN_START_TIME_TSF,
	NL80211_ATTR_SCAN_START_TIME_TSF_BSSID,
	NL80211_ATTR_MEASUREMENT_DURATION,
	NL80211_ATTR_MEASUREMENT_DURATION_MANDATORY,
	NL80211_ATTR_MESH_PEER_AID,
	NL80211_ATTR_NAN_MASTER_PREF,
	NL80211_ATTR_BANDS,
	NL80211_ATTR_NAN_FUNC,
	NL80211_ATTR_NAN_MATCH,
	NL80211_ATTR_FILS_KEK,
	NL80211_ATTR_FILS_NONCES,
	NL80211_ATTR_MULTICAST_TO_UNICAST_ENABLED,
	NL80211_ATTR_BSSID,
	NL80211_ATTR_SCHED_SCAN_RELATIVE_RSSI,
	NL80211_ATTR_SCHED_SCAN_RSSI_ADJUST,
	NL80211_ATTR_TIMEOUT_REASON,
	NL80211_ATTR_FILS_ERP_USERNAME,
	NL80211_ATTR_FILS_ERP_REALM,
	NL80211_ATTR_FILS_ERP_NEXT_SEQ_NUM,
	NL80211_ATTR_FILS_ERP_RRK,
	NL80211_ATTR_FILS_CACHE_ID,
	NL80211_ATTR_PMK,
	NL80211_ATTR_SCHED_SCAN_MULTI,
	NL80211_ATTR_SCHED_SCAN_MAX_REQS,
	NL80211_ATTR_WANT_1X_4WAY_HS,
	NL80211_ATTR_PMKR0_NAME,
	NL80211_ATTR_PORT_AUTHORIZED,
	NL80211_ATTR_EXTERNAL_AUTH_ACTION,
	NL80211_ATTR_EXTERNAL_AUTH_SUPPORT,
	NL80211_ATTR_NSS,
	NL80211_ATTR_ACK_SIGNAL,
	NL80211_ATTR_CONTROL_PORT_OVER_NL80211,
	NL80211_ATTR_TXQ_STATS,
	NL80211_ATTR_TXQ_LIMIT,
	NL80211_ATTR_TXQ_MEMORY_LIMIT,
	NL80211_ATTR_TXQ_QUANTUM,
	NL80211_ATTR_HE_CAPABILITY,
	NL80211_ATTR_FTM_RESPONDER,
	NL80211_ATTR_FTM_RESPONDER_STATS,
	NL80211_ATTR_TIMEOUT,
	NL80211_ATTR_PEER_MEASUREMENTS,
	NL80211_ATTR_AIRTIME_WEIGHT,
	NL80211_ATTR_STA_TX_POWER_SETTING,
	NL80211_ATTR_STA_TX_POWER,
	NL80211_ATTR_SAE_PASSWORD,
	NL80211_ATTR_TWT_RESPONDER,
	NL80211_ATTR_HE_OBSS_PD,
	NL80211_ATTR_WIPHY_EDMG_CHANNELS,
	NL80211_ATTR_WIPHY_EDMG_BW_CONFIG,
	NL80211_ATTR_VLAN_ID,
	NL80211_ATTR_HE_BSS_COLOR,
	NL80211_ATTR_IFTYPE_AKM_SUITES,
	NL80211_ATTR_TID_CONFIG,
	NL80211_ATTR_CONTROL_PORT_NO_PREAUTH,
	NL80211_ATTR_PMK_LIFETIME,
	NL80211_ATTR_PMK_REAUTH_THRESHOLD,
	NL80211_ATTR_RECEIVE_MULTICAST,
	NL80211_ATTR_WIPHY_FREQ_OFFSET,
	NL80211_ATTR_CENTER_FREQ1_OFFSET,
	NL80211_ATTR_SCAN_FREQ_KHZ,
	NL80211_ATTR_HE_6GHZ_CAPABILITY,
	NL80211_ATTR_FILS_DISCOVERY,
	NL80211_ATTR_UNSOL_BCAST_PROBE_RESP,
	NL80211_ATTR_S1G_CAPABILITY,
	NL80211_ATTR_S1G_CAPABILITY_MASK,
	NL80211_ATTR_SAE_PWE,
	NL80211_ATTR_RECONNECT_REQUESTED,
	NL80211_ATTR_SAR_SPEC,
	NL80211_ATTR_DISABLE_HE,
	NL80211_ATTR_OBSS_COLOR_BITMAP,
	NL80211_ATTR_COLOR_CHANGE_COUNT,
	NL80211_ATTR_COLOR_CHANGE_COLOR,
	NL80211_ATTR_COLOR_CHANGE_ELEMS,
	NL80211_ATTR_MBSSID_CONFIG,
	NL80211_ATTR_MBSSID_ELEMS,
	NL80211_ATTR_RADAR_BACKGROUND,
	NL80211_ATTR_AP_SETTINGS_FLAGS,
	NL80211_ATTR_EHT_CAPABILITY,
	NL80211_ATTR_DISABLE_EHT,
	NL80211_ATTR_MLO_LINKS,
	NL80211_ATTR_MLO_LINK_ID,
	NL80211_ATTR_MLD_ADDR,
	NL80211_ATTR_MLO_SUPPORT,
	NL80211_ATTR_MAX_NUM_AKM_SUITES,
	NL80211_ATTR_EML_CAPABILITY,
	NL80211_ATTR_MLD_CAPA_AND_OPS,
	NL80211_ATTR_TX_HW_TIMESTAMP,
	NL80211_ATTR_RX_HW_TIMESTAMP,
	NL80211_ATTR_TD_BITMAP,
	NL80211_ATTR_PUNCT_BITMAP,
	NL80211_ATTR_MAX_HW_TIMESTAMP_PEERS,
	NL80211_ATTR_HW_TIMESTAMP_ENABLED,
	NL80211_ATTR_EMA_RNR_ELEMS,
	NL80211_ATTR_MLO_LINK_DISABLED,
	NL80211_ATTR_BSS_DUMP_INCLUDE_USE_DATA,
	NL80211_ATTR_MLO_TTLM_DLINK,
	NL80211_ATTR_MLO_TTLM_ULINK,
	NL80211_ATTR_ASSOC_SPP_AMSDU,
	NL80211_ATTR_WIPHY_RADIOS,
	NL80211_ATTR_WIPHY_INTERFACE_COMBINATIONS,
	NL80211_ATTR_VIF_RADIO_MASK,
	NL80211_ATTR_SUPPORTED_SELECTORS,
	NL80211_ATTR_MLO_RECONF_REM_LINKS,
	NL80211_ATTR_EPCS,
	NL80211_ATTR_ASSOC_MLD_EXT_CAPA_OPS,
	NL80211_ATTR_WIPHY_RADIO_INDEX,
	NL80211_ATTR_S1G_LONG_BEACON_PERIOD,
	NL80211_ATTR_S1G_SHORT_BEACON,
	NL80211_ATTR_BSS_PARAM,
	NL80211_ATTR_NAN_CONFIG,
	NL80211_ATTR_NAN_NEW_CLUSTER,
	NL80211_ATTR_NAN_CAPABILITIES,
	NL80211_ATTR_S1G_PRIMARY_2MHZ,
	NL80211_ATTR_EPP_PEER,
	NL80211_ATTR_UHR_CAPABILITY,
	NL80211_ATTR_DISABLE_UHR,
	NL80211_ATTR_INCUMBENT_SIGNAL_INTERFERENCE_BITMAP,
	NL80211_ATTR_UHR_OPERATION,
	NL80211_ATTR_NAN_CHANNEL,
	NL80211_ATTR_NAN_CHANNEL_ENTRY,
	NL80211_ATTR_NAN_TIME_SLOTS,
	NL80211_ATTR_NAN_RX_NSS,
	NL80211_ATTR_NAN_AVAIL_BLOB,
	NL80211_ATTR_NAN_SCHED_DEFERRED,
	NL80211_ATTR_NAN_SCHED_UPDATE_SUCCESS,
	__NL80211_ATTR_AFTER_LAST,
	NUM_NL80211_ATTR = __NL80211_ATTR_AFTER_LAST,
	NL80211_ATTR_MAX = __NL80211_ATTR_AFTER_LAST - 1
};
#define NL80211_ATTR_SCAN_GENERATION NL80211_ATTR_GENERATION
#define	NL80211_ATTR_MESH_PARAMS NL80211_ATTR_MESH_CONFIG
#define NL80211_ATTR_IFACE_SOCKET_OWNER NL80211_ATTR_SOCKET_OWNER
#define NL80211_ATTR_SAE_DATA NL80211_ATTR_AUTH_DATA
#define NL80211_ATTR_CSA_C_OFF_BEACON NL80211_ATTR_CNTDWN_OFFS_BEACON
#define NL80211_ATTR_CSA_C_OFF_PRESP NL80211_ATTR_CNTDWN_OFFS_PRESP
#define NL80211_CMD_CONNECT NL80211_CMD_CONNECT
#define NL80211_ATTR_HT_CAPABILITY NL80211_ATTR_HT_CAPABILITY
#define NL80211_ATTR_BSS_BASIC_RATES NL80211_ATTR_BSS_BASIC_RATES
#define NL80211_ATTR_WIPHY_TXQ_PARAMS NL80211_ATTR_WIPHY_TXQ_PARAMS
#define NL80211_ATTR_WIPHY_FREQ NL80211_ATTR_WIPHY_FREQ
#define NL80211_ATTR_WIPHY_CHANNEL_TYPE NL80211_ATTR_WIPHY_CHANNEL_TYPE
#define NL80211_ATTR_MGMT_SUBTYPE NL80211_ATTR_MGMT_SUBTYPE
#define NL80211_ATTR_IE NL80211_ATTR_IE
#define NL80211_ATTR_REG_INITIATOR NL80211_ATTR_REG_INITIATOR
#define NL80211_ATTR_REG_TYPE NL80211_ATTR_REG_TYPE
#define NL80211_ATTR_FRAME NL80211_ATTR_FRAME
#define NL80211_ATTR_SSID NL80211_ATTR_SSID
#define NL80211_ATTR_AUTH_TYPE NL80211_ATTR_AUTH_TYPE
#define NL80211_ATTR_REASON_CODE NL80211_ATTR_REASON_CODE
#define NL80211_ATTR_CIPHER_SUITES_PAIRWISE NL80211_ATTR_CIPHER_SUITES_PAIRWISE
#define NL80211_ATTR_CIPHER_SUITE_GROUP NL80211_ATTR_CIPHER_SUITE_GROUP
#define NL80211_ATTR_WPA_VERSIONS NL80211_ATTR_WPA_VERSIONS
#define NL80211_ATTR_AKM_SUITES NL80211_ATTR_AKM_SUITES
#define NL80211_ATTR_KEY NL80211_ATTR_KEY
#define NL80211_ATTR_KEYS NL80211_ATTR_KEYS
#define NL80211_ATTR_FEATURE_FLAGS NL80211_ATTR_FEATURE_FLAGS
#define NL80211_WIPHY_NAME_MAXLEN		64
#define NL80211_MAX_SUPP_RATES			32
#define NL80211_MAX_SUPP_SELECTORS		128
#define NL80211_MAX_SUPP_HT_RATES		77
#define NL80211_MAX_SUPP_REG_RULES		128
#define NL80211_TKIP_DATA_OFFSET_ENCR_KEY	0
#define NL80211_TKIP_DATA_OFFSET_TX_MIC_KEY	16
#define NL80211_TKIP_DATA_OFFSET_RX_MIC_KEY	24
#define NL80211_HT_CAPABILITY_LEN		26
#define NL80211_VHT_CAPABILITY_LEN		12
#define NL80211_HE_MIN_CAPABILITY_LEN           16
#define NL80211_HE_MAX_CAPABILITY_LEN           54
#define NL80211_MAX_NR_CIPHER_SUITES		5
#define NL80211_MAX_NR_AKM_SUITES		2
#define NL80211_EHT_MIN_CAPABILITY_LEN          13
#define NL80211_EHT_MAX_CAPABILITY_LEN          51
#define NL80211_MIN_REMAIN_ON_CHANNEL_TIME	10
#define NL80211_SCAN_RSSI_THOLD_OFF		-300
#define NL80211_CQM_TXE_MAX_INTVL		1800
enum nl80211_iftype {
	NL80211_IFTYPE_UNSPECIFIED,
	NL80211_IFTYPE_ADHOC,
	NL80211_IFTYPE_STATION,
	NL80211_IFTYPE_AP,
	NL80211_IFTYPE_AP_VLAN,
	NL80211_IFTYPE_WDS,
	NL80211_IFTYPE_MONITOR,
	NL80211_IFTYPE_MESH_POINT,
	NL80211_IFTYPE_P2P_CLIENT,
	NL80211_IFTYPE_P2P_GO,
	NL80211_IFTYPE_P2P_DEVICE,
	NL80211_IFTYPE_OCB,
	NL80211_IFTYPE_NAN,
	NL80211_IFTYPE_NAN_DATA,
	NUM_NL80211_IFTYPES,
	NL80211_IFTYPE_MAX = NUM_NL80211_IFTYPES - 1
};
enum nl80211_sta_flags {
	__NL80211_STA_FLAG_INVALID,
	NL80211_STA_FLAG_AUTHORIZED,
	NL80211_STA_FLAG_SHORT_PREAMBLE,
	NL80211_STA_FLAG_WME,
	NL80211_STA_FLAG_MFP,
	NL80211_STA_FLAG_AUTHENTICATED,
	NL80211_STA_FLAG_TDLS_PEER,
	NL80211_STA_FLAG_ASSOCIATED,
	NL80211_STA_FLAG_SPP_AMSDU,
	__NL80211_STA_FLAG_AFTER_LAST,
	NL80211_STA_FLAG_MAX = __NL80211_STA_FLAG_AFTER_LAST - 1
};
enum nl80211_sta_p2p_ps_status {
	NL80211_P2P_PS_UNSUPPORTED = 0,
	NL80211_P2P_PS_SUPPORTED,
	NUM_NL80211_P2P_PS_STATUS,
};
#define NL80211_STA_FLAG_MAX_OLD_API	NL80211_STA_FLAG_TDLS_PEER
struct nl80211_sta_flag_update {
	__u32 mask;
	__u32 set;
} __attribute__((packed));
enum nl80211_he_gi {
	NL80211_RATE_INFO_HE_GI_0_8,
	NL80211_RATE_INFO_HE_GI_1_6,
	NL80211_RATE_INFO_HE_GI_3_2,
};
enum nl80211_he_ltf {
	NL80211_RATE_INFO_HE_1XLTF,
	NL80211_RATE_INFO_HE_2XLTF,
	NL80211_RATE_INFO_HE_4XLTF,
};
enum nl80211_he_ru_alloc {
	NL80211_RATE_INFO_HE_RU_ALLOC_26,
	NL80211_RATE_INFO_HE_RU_ALLOC_52,
	NL80211_RATE_INFO_HE_RU_ALLOC_106,
	NL80211_RATE_INFO_HE_RU_ALLOC_242,
	NL80211_RATE_INFO_HE_RU_ALLOC_484,
	NL80211_RATE_INFO_HE_RU_ALLOC_996,
	NL80211_RATE_INFO_HE_RU_ALLOC_2x996,
};
enum nl80211_eht_gi {
	NL80211_RATE_INFO_EHT_GI_0_8,
	NL80211_RATE_INFO_EHT_GI_1_6,
	NL80211_RATE_INFO_EHT_GI_3_2,
};
enum nl80211_eht_ltf {
	NL80211_RATE_INFO_EHT_1XLTF,
	NL80211_RATE_INFO_EHT_2XLTF,
	NL80211_RATE_INFO_EHT_4XLTF,
	NL80211_RATE_INFO_EHT_6XLTF,
	NL80211_RATE_INFO_EHT_8XLTF,
};
enum nl80211_eht_ru_alloc {
	NL80211_RATE_INFO_EHT_RU_ALLOC_26,
	NL80211_RATE_INFO_EHT_RU_ALLOC_52,
	NL80211_RATE_INFO_EHT_RU_ALLOC_52P26,
	NL80211_RATE_INFO_EHT_RU_ALLOC_106,
	NL80211_RATE_INFO_EHT_RU_ALLOC_106P26,
	NL80211_RATE_INFO_EHT_RU_ALLOC_242,
	NL80211_RATE_INFO_EHT_RU_ALLOC_484,
	NL80211_RATE_INFO_EHT_RU_ALLOC_484P242,
	NL80211_RATE_INFO_EHT_RU_ALLOC_996,
	NL80211_RATE_INFO_EHT_RU_ALLOC_996P484,
	NL80211_RATE_INFO_EHT_RU_ALLOC_996P484P242,
	NL80211_RATE_INFO_EHT_RU_ALLOC_2x996,
	NL80211_RATE_INFO_EHT_RU_ALLOC_2x996P484,
	NL80211_RATE_INFO_EHT_RU_ALLOC_3x996,
	NL80211_RATE_INFO_EHT_RU_ALLOC_3x996P484,
	NL80211_RATE_INFO_EHT_RU_ALLOC_4x996,
};
enum nl80211_rate_info {
	__NL80211_RATE_INFO_INVALID,
	NL80211_RATE_INFO_BITRATE,
	NL80211_RATE_INFO_MCS,
	NL80211_RATE_INFO_40_MHZ_WIDTH,
	NL80211_RATE_INFO_SHORT_GI,
	NL80211_RATE_INFO_BITRATE32,
	NL80211_RATE_INFO_VHT_MCS,
	NL80211_RATE_INFO_VHT_NSS,
	NL80211_RATE_INFO_80_MHZ_WIDTH,
	NL80211_RATE_INFO_80P80_MHZ_WIDTH,
	NL80211_RATE_INFO_160_MHZ_WIDTH,
	NL80211_RATE_INFO_10_MHZ_WIDTH,
	NL80211_RATE_INFO_5_MHZ_WIDTH,
	NL80211_RATE_INFO_HE_MCS,
	NL80211_RATE_INFO_HE_NSS,
	NL80211_RATE_INFO_HE_GI,
	NL80211_RATE_INFO_HE_DCM,
	NL80211_RATE_INFO_HE_RU_ALLOC,
	NL80211_RATE_INFO_320_MHZ_WIDTH,
	NL80211_RATE_INFO_EHT_MCS,
	NL80211_RATE_INFO_EHT_NSS,
	NL80211_RATE_INFO_EHT_GI,
	NL80211_RATE_INFO_EHT_RU_ALLOC,
	NL80211_RATE_INFO_S1G_MCS,
	NL80211_RATE_INFO_S1G_NSS,
	NL80211_RATE_INFO_1_MHZ_WIDTH,
	NL80211_RATE_INFO_2_MHZ_WIDTH,
	NL80211_RATE_INFO_4_MHZ_WIDTH,
	NL80211_RATE_INFO_8_MHZ_WIDTH,
	NL80211_RATE_INFO_16_MHZ_WIDTH,
	NL80211_RATE_INFO_UHR_MCS,
	NL80211_RATE_INFO_UHR_ELR,
	NL80211_RATE_INFO_UHR_IM,
	__NL80211_RATE_INFO_AFTER_LAST,
	NL80211_RATE_INFO_MAX = __NL80211_RATE_INFO_AFTER_LAST - 1
};
enum nl80211_sta_bss_param {
	__NL80211_STA_BSS_PARAM_INVALID,
	NL80211_STA_BSS_PARAM_CTS_PROT,
	NL80211_STA_BSS_PARAM_SHORT_PREAMBLE,
	NL80211_STA_BSS_PARAM_SHORT_SLOT_TIME,
	NL80211_STA_BSS_PARAM_DTIM_PERIOD,
	NL80211_STA_BSS_PARAM_BEACON_INTERVAL,
	__NL80211_STA_BSS_PARAM_AFTER_LAST,
	NL80211_STA_BSS_PARAM_MAX = __NL80211_STA_BSS_PARAM_AFTER_LAST - 1
};
enum nl80211_sta_info {
	__NL80211_STA_INFO_INVALID,
	NL80211_STA_INFO_INACTIVE_TIME,
	NL80211_STA_INFO_RX_BYTES,
	NL80211_STA_INFO_TX_BYTES,
	NL80211_STA_INFO_LLID,
	NL80211_STA_INFO_PLID,
	NL80211_STA_INFO_PLINK_STATE,
	NL80211_STA_INFO_SIGNAL,
	NL80211_STA_INFO_TX_BITRATE,
	NL80211_STA_INFO_RX_PACKETS,
	NL80211_STA_INFO_TX_PACKETS,
	NL80211_STA_INFO_TX_RETRIES,
	NL80211_STA_INFO_TX_FAILED,
	NL80211_STA_INFO_SIGNAL_AVG,
	NL80211_STA_INFO_RX_BITRATE,
	NL80211_STA_INFO_BSS_PARAM,
	NL80211_STA_INFO_CONNECTED_TIME,
	NL80211_STA_INFO_STA_FLAGS,
	NL80211_STA_INFO_BEACON_LOSS,
	NL80211_STA_INFO_T_OFFSET,
	NL80211_STA_INFO_LOCAL_PM,
	NL80211_STA_INFO_PEER_PM,
	NL80211_STA_INFO_NONPEER_PM,
	NL80211_STA_INFO_RX_BYTES64,
	NL80211_STA_INFO_TX_BYTES64,
	NL80211_STA_INFO_CHAIN_SIGNAL,
	NL80211_STA_INFO_CHAIN_SIGNAL_AVG,
	NL80211_STA_INFO_EXPECTED_THROUGHPUT,
	NL80211_STA_INFO_RX_DROP_MISC,
	NL80211_STA_INFO_BEACON_RX,
	NL80211_STA_INFO_BEACON_SIGNAL_AVG,
	NL80211_STA_INFO_TID_STATS,
	NL80211_STA_INFO_RX_DURATION,
	NL80211_STA_INFO_PAD,
	NL80211_STA_INFO_ACK_SIGNAL,
	NL80211_STA_INFO_ACK_SIGNAL_AVG,
	NL80211_STA_INFO_RX_MPDUS,
	NL80211_STA_INFO_FCS_ERROR_COUNT,
	NL80211_STA_INFO_CONNECTED_TO_GATE,
	NL80211_STA_INFO_TX_DURATION,
	NL80211_STA_INFO_AIRTIME_WEIGHT,
	NL80211_STA_INFO_AIRTIME_LINK_METRIC,
	NL80211_STA_INFO_ASSOC_AT_BOOTTIME,
	NL80211_STA_INFO_CONNECTED_TO_AS,
	__NL80211_STA_INFO_AFTER_LAST,
	NL80211_STA_INFO_MAX = __NL80211_STA_INFO_AFTER_LAST - 1
};
#define NL80211_STA_INFO_DATA_ACK_SIGNAL_AVG NL80211_STA_INFO_ACK_SIGNAL_AVG
enum nl80211_tid_stats {
	__NL80211_TID_STATS_INVALID,
	NL80211_TID_STATS_RX_MSDU,
	NL80211_TID_STATS_TX_MSDU,
	NL80211_TID_STATS_TX_MSDU_RETRIES,
	NL80211_TID_STATS_TX_MSDU_FAILED,
	NL80211_TID_STATS_PAD,
	NL80211_TID_STATS_TXQ_STATS,
	NUM_NL80211_TID_STATS,
	NL80211_TID_STATS_MAX = NUM_NL80211_TID_STATS - 1
};
enum nl80211_txq_stats {
	__NL80211_TXQ_STATS_INVALID,
	NL80211_TXQ_STATS_BACKLOG_BYTES,
	NL80211_TXQ_STATS_BACKLOG_PACKETS,
	NL80211_TXQ_STATS_FLOWS,
	NL80211_TXQ_STATS_DROPS,
	NL80211_TXQ_STATS_ECN_MARKS,
	NL80211_TXQ_STATS_OVERLIMIT,
	NL80211_TXQ_STATS_OVERMEMORY,
	NL80211_TXQ_STATS_COLLISIONS,
	NL80211_TXQ_STATS_TX_BYTES,
	NL80211_TXQ_STATS_TX_PACKETS,
	NL80211_TXQ_STATS_MAX_FLOWS,
	NUM_NL80211_TXQ_STATS,
	NL80211_TXQ_STATS_MAX = NUM_NL80211_TXQ_STATS - 1
};
enum nl80211_mpath_flags {
	NL80211_MPATH_FLAG_ACTIVE =	1<<0,
	NL80211_MPATH_FLAG_RESOLVING =	1<<1,
	NL80211_MPATH_FLAG_SN_VALID =	1<<2,
	NL80211_MPATH_FLAG_FIXED =	1<<3,
	NL80211_MPATH_FLAG_RESOLVED =	1<<4,
};
enum nl80211_mpath_info {
	__NL80211_MPATH_INFO_INVALID,
	NL80211_MPATH_INFO_FRAME_QLEN,
	NL80211_MPATH_INFO_SN,
	NL80211_MPATH_INFO_METRIC,
	NL80211_MPATH_INFO_EXPTIME,
	NL80211_MPATH_INFO_FLAGS,
	NL80211_MPATH_INFO_DISCOVERY_TIMEOUT,
	NL80211_MPATH_INFO_DISCOVERY_RETRIES,
	NL80211_MPATH_INFO_HOP_COUNT,
	NL80211_MPATH_INFO_PATH_CHANGE,
	__NL80211_MPATH_INFO_AFTER_LAST,
	NL80211_MPATH_INFO_MAX = __NL80211_MPATH_INFO_AFTER_LAST - 1
};
enum nl80211_band_iftype_attr {
	__NL80211_BAND_IFTYPE_ATTR_INVALID,
	NL80211_BAND_IFTYPE_ATTR_IFTYPES,
	NL80211_BAND_IFTYPE_ATTR_HE_CAP_MAC,
	NL80211_BAND_IFTYPE_ATTR_HE_CAP_PHY,
	NL80211_BAND_IFTYPE_ATTR_HE_CAP_MCS_SET,
	NL80211_BAND_IFTYPE_ATTR_HE_CAP_PPE,
	NL80211_BAND_IFTYPE_ATTR_HE_6GHZ_CAPA,
	NL80211_BAND_IFTYPE_ATTR_VENDOR_ELEMS,
	NL80211_BAND_IFTYPE_ATTR_EHT_CAP_MAC,
	NL80211_BAND_IFTYPE_ATTR_EHT_CAP_PHY,
	NL80211_BAND_IFTYPE_ATTR_EHT_CAP_MCS_SET,
	NL80211_BAND_IFTYPE_ATTR_EHT_CAP_PPE,
	NL80211_BAND_IFTYPE_ATTR_UHR_CAP_MAC,
	NL80211_BAND_IFTYPE_ATTR_UHR_CAP_PHY,
	__NL80211_BAND_IFTYPE_ATTR_AFTER_LAST,
	NL80211_BAND_IFTYPE_ATTR_MAX = __NL80211_BAND_IFTYPE_ATTR_AFTER_LAST - 1
};
enum nl80211_band_attr {
	__NL80211_BAND_ATTR_INVALID,
	NL80211_BAND_ATTR_FREQS,
	NL80211_BAND_ATTR_RATES,
	NL80211_BAND_ATTR_HT_MCS_SET,
	NL80211_BAND_ATTR_HT_CAPA,
	NL80211_BAND_ATTR_HT_AMPDU_FACTOR,
	NL80211_BAND_ATTR_HT_AMPDU_DENSITY,
	NL80211_BAND_ATTR_VHT_MCS_SET,
	NL80211_BAND_ATTR_VHT_CAPA,
	NL80211_BAND_ATTR_IFTYPE_DATA,
	NL80211_BAND_ATTR_EDMG_CHANNELS,
	NL80211_BAND_ATTR_EDMG_BW_CONFIG,
	NL80211_BAND_ATTR_S1G_MCS_NSS_SET,
	NL80211_BAND_ATTR_S1G_CAPA,
	__NL80211_BAND_ATTR_AFTER_LAST,
	NL80211_BAND_ATTR_MAX = __NL80211_BAND_ATTR_AFTER_LAST - 1
};
#define NL80211_BAND_ATTR_HT_CAPA NL80211_BAND_ATTR_HT_CAPA
enum nl80211_wmm_rule {
	__NL80211_WMMR_INVALID,
	NL80211_WMMR_CW_MIN,
	NL80211_WMMR_CW_MAX,
	NL80211_WMMR_AIFSN,
	NL80211_WMMR_TXOP,
	__NL80211_WMMR_LAST,
	NL80211_WMMR_MAX = __NL80211_WMMR_LAST - 1
};
enum nl80211_frequency_attr {
	__NL80211_FREQUENCY_ATTR_INVALID,
	NL80211_FREQUENCY_ATTR_FREQ,
	NL80211_FREQUENCY_ATTR_DISABLED,
	NL80211_FREQUENCY_ATTR_NO_IR,
	__NL80211_FREQUENCY_ATTR_NO_IBSS,
	NL80211_FREQUENCY_ATTR_RADAR,
	NL80211_FREQUENCY_ATTR_MAX_TX_POWER,
	NL80211_FREQUENCY_ATTR_DFS_STATE,
	NL80211_FREQUENCY_ATTR_DFS_TIME,
	NL80211_FREQUENCY_ATTR_NO_HT40_MINUS,
	NL80211_FREQUENCY_ATTR_NO_HT40_PLUS,
	NL80211_FREQUENCY_ATTR_NO_80MHZ,
	NL80211_FREQUENCY_ATTR_NO_160MHZ,
	NL80211_FREQUENCY_ATTR_DFS_CAC_TIME,
	NL80211_FREQUENCY_ATTR_INDOOR_ONLY,
	NL80211_FREQUENCY_ATTR_IR_CONCURRENT,
	NL80211_FREQUENCY_ATTR_NO_20MHZ,
	NL80211_FREQUENCY_ATTR_NO_10MHZ,
	NL80211_FREQUENCY_ATTR_WMM,
	NL80211_FREQUENCY_ATTR_NO_HE,
	NL80211_FREQUENCY_ATTR_OFFSET,
	NL80211_FREQUENCY_ATTR_1MHZ,
	NL80211_FREQUENCY_ATTR_2MHZ,
	NL80211_FREQUENCY_ATTR_4MHZ,
	NL80211_FREQUENCY_ATTR_8MHZ,
	NL80211_FREQUENCY_ATTR_16MHZ,
	NL80211_FREQUENCY_ATTR_NO_320MHZ,
	NL80211_FREQUENCY_ATTR_NO_EHT,
	NL80211_FREQUENCY_ATTR_PSD,
	NL80211_FREQUENCY_ATTR_DFS_CONCURRENT,
	NL80211_FREQUENCY_ATTR_NO_6GHZ_VLP_CLIENT,
	NL80211_FREQUENCY_ATTR_NO_6GHZ_AFC_CLIENT,
	NL80211_FREQUENCY_ATTR_CAN_MONITOR,
	NL80211_FREQUENCY_ATTR_ALLOW_6GHZ_VLP_AP,
	NL80211_FREQUENCY_ATTR_ALLOW_20MHZ_ACTIVITY,
	NL80211_FREQUENCY_ATTR_NO_4MHZ,
	NL80211_FREQUENCY_ATTR_NO_8MHZ,
	NL80211_FREQUENCY_ATTR_NO_16MHZ,
	NL80211_FREQUENCY_ATTR_S1G_NO_PRIMARY,
	NL80211_FREQUENCY_ATTR_NO_UHR,
	__NL80211_FREQUENCY_ATTR_AFTER_LAST,
	NL80211_FREQUENCY_ATTR_MAX = __NL80211_FREQUENCY_ATTR_AFTER_LAST - 1
};
#define NL80211_FREQUENCY_ATTR_MAX_TX_POWER NL80211_FREQUENCY_ATTR_MAX_TX_POWER
#define NL80211_FREQUENCY_ATTR_PASSIVE_SCAN	NL80211_FREQUENCY_ATTR_NO_IR
#define NL80211_FREQUENCY_ATTR_NO_IBSS		NL80211_FREQUENCY_ATTR_NO_IR
#define NL80211_FREQUENCY_ATTR_NO_IR		NL80211_FREQUENCY_ATTR_NO_IR
#define NL80211_FREQUENCY_ATTR_GO_CONCURRENT \
					NL80211_FREQUENCY_ATTR_IR_CONCURRENT
#define NL80211_FREQUENCY_ATTR_NO_UHB_VLP_CLIENT \
	NL80211_FREQUENCY_ATTR_NO_6GHZ_VLP_CLIENT
#define NL80211_FREQUENCY_ATTR_NO_UHB_AFC_CLIENT \
	NL80211_FREQUENCY_ATTR_NO_6GHZ_AFC_CLIENT
enum nl80211_bitrate_attr {
	__NL80211_BITRATE_ATTR_INVALID,
	NL80211_BITRATE_ATTR_RATE,
	NL80211_BITRATE_ATTR_2GHZ_SHORTPREAMBLE,
	__NL80211_BITRATE_ATTR_AFTER_LAST,
	NL80211_BITRATE_ATTR_MAX = __NL80211_BITRATE_ATTR_AFTER_LAST - 1
};
enum nl80211_reg_initiator {
	NL80211_REGDOM_SET_BY_CORE,
	NL80211_REGDOM_SET_BY_USER,
	NL80211_REGDOM_SET_BY_DRIVER,
	NL80211_REGDOM_SET_BY_COUNTRY_IE,
};
enum nl80211_reg_type {
	NL80211_REGDOM_TYPE_COUNTRY,
	NL80211_REGDOM_TYPE_WORLD,
	NL80211_REGDOM_TYPE_CUSTOM_WORLD,
	NL80211_REGDOM_TYPE_INTERSECTION,
};
enum nl80211_reg_rule_attr {
	__NL80211_REG_RULE_ATTR_INVALID,
	NL80211_ATTR_REG_RULE_FLAGS,
	NL80211_ATTR_FREQ_RANGE_START,
	NL80211_ATTR_FREQ_RANGE_END,
	NL80211_ATTR_FREQ_RANGE_MAX_BW,
	NL80211_ATTR_POWER_RULE_MAX_ANT_GAIN,
	NL80211_ATTR_POWER_RULE_MAX_EIRP,
	NL80211_ATTR_DFS_CAC_TIME,
	NL80211_ATTR_POWER_RULE_PSD,
	__NL80211_REG_RULE_ATTR_AFTER_LAST,
	NL80211_REG_RULE_ATTR_MAX = __NL80211_REG_RULE_ATTR_AFTER_LAST - 1
};
enum nl80211_sched_scan_match_attr {
	__NL80211_SCHED_SCAN_MATCH_ATTR_INVALID,
	NL80211_SCHED_SCAN_MATCH_ATTR_SSID,
	NL80211_SCHED_SCAN_MATCH_ATTR_RSSI,
	NL80211_SCHED_SCAN_MATCH_ATTR_RELATIVE_RSSI,
	NL80211_SCHED_SCAN_MATCH_ATTR_RSSI_ADJUST,
	NL80211_SCHED_SCAN_MATCH_ATTR_BSSID,
	NL80211_SCHED_SCAN_MATCH_PER_BAND_RSSI,  
	__NL80211_SCHED_SCAN_MATCH_ATTR_AFTER_LAST,
	NL80211_SCHED_SCAN_MATCH_ATTR_MAX =
		__NL80211_SCHED_SCAN_MATCH_ATTR_AFTER_LAST - 1
};
#define NL80211_ATTR_SCHED_SCAN_MATCH_SSID NL80211_SCHED_SCAN_MATCH_ATTR_SSID
enum nl80211_reg_rule_flags {
	NL80211_RRF_NO_OFDM                 = 1 << 0,
	NL80211_RRF_NO_CCK                  = 1 << 1,
	NL80211_RRF_NO_INDOOR               = 1 << 2,
	NL80211_RRF_NO_OUTDOOR              = 1 << 3,
	NL80211_RRF_DFS                     = 1 << 4,
	NL80211_RRF_PTP_ONLY                = 1 << 5,
	NL80211_RRF_PTMP_ONLY               = 1 << 6,
	NL80211_RRF_NO_IR                   = 1 << 7,
	__NL80211_RRF_NO_IBSS               = 1 << 8,
	NL80211_RRF_AUTO_BW                 = 1 << 11,
	NL80211_RRF_IR_CONCURRENT           = 1 << 12,
	NL80211_RRF_NO_HT40MINUS            = 1 << 13,
	NL80211_RRF_NO_HT40PLUS             = 1 << 14,
	NL80211_RRF_NO_80MHZ                = 1 << 15,
	NL80211_RRF_NO_160MHZ               = 1 << 16,
	NL80211_RRF_NO_HE                   = 1 << 17,
	NL80211_RRF_NO_320MHZ               = 1 << 18,
	NL80211_RRF_NO_EHT                  = 1 << 19,
	NL80211_RRF_PSD                     = 1 << 20,
	NL80211_RRF_DFS_CONCURRENT          = 1 << 21,
	NL80211_RRF_NO_6GHZ_VLP_CLIENT      = 1 << 22,
	NL80211_RRF_NO_6GHZ_AFC_CLIENT      = 1 << 23,
	NL80211_RRF_ALLOW_6GHZ_VLP_AP       = 1 << 24,
	NL80211_RRF_ALLOW_20MHZ_ACTIVITY    = 1 << 25,
	NL80211_RRF_NO_UHR		    = 1 << 26,
};
#define NL80211_RRF_PASSIVE_SCAN	NL80211_RRF_NO_IR
#define NL80211_RRF_NO_IBSS		NL80211_RRF_NO_IR
#define NL80211_RRF_NO_IR		NL80211_RRF_NO_IR
#define NL80211_RRF_NO_HT40		(NL80211_RRF_NO_HT40MINUS |\
					 NL80211_RRF_NO_HT40PLUS)
#define NL80211_RRF_GO_CONCURRENT	NL80211_RRF_IR_CONCURRENT
#define NL80211_RRF_NO_UHB_VLP_CLIENT	NL80211_RRF_NO_6GHZ_VLP_CLIENT
#define NL80211_RRF_NO_UHB_AFC_CLIENT	NL80211_RRF_NO_6GHZ_AFC_CLIENT
#define NL80211_RRF_NO_IR_ALL		(NL80211_RRF_NO_IR | __NL80211_RRF_NO_IBSS)
enum nl80211_dfs_regions {
	NL80211_DFS_UNSET	= 0,
	NL80211_DFS_FCC		= 1,
	NL80211_DFS_ETSI	= 2,
	NL80211_DFS_JP		= 3,
};
enum nl80211_user_reg_hint_type {
	NL80211_USER_REG_HINT_USER	= 0,
	NL80211_USER_REG_HINT_CELL_BASE = 1,
	NL80211_USER_REG_HINT_INDOOR    = 2,
};
enum nl80211_survey_info {
	__NL80211_SURVEY_INFO_INVALID,
	NL80211_SURVEY_INFO_FREQUENCY,
	NL80211_SURVEY_INFO_NOISE,
	NL80211_SURVEY_INFO_IN_USE,
	NL80211_SURVEY_INFO_TIME,
	NL80211_SURVEY_INFO_TIME_BUSY,
	NL80211_SURVEY_INFO_TIME_EXT_BUSY,
	NL80211_SURVEY_INFO_TIME_RX,
	NL80211_SURVEY_INFO_TIME_TX,
	NL80211_SURVEY_INFO_TIME_SCAN,
	NL80211_SURVEY_INFO_PAD,
	NL80211_SURVEY_INFO_TIME_BSS_RX,
	NL80211_SURVEY_INFO_FREQUENCY_OFFSET,
	__NL80211_SURVEY_INFO_AFTER_LAST,
	NL80211_SURVEY_INFO_MAX = __NL80211_SURVEY_INFO_AFTER_LAST - 1
};
#define NL80211_SURVEY_INFO_CHANNEL_TIME		NL80211_SURVEY_INFO_TIME
#define NL80211_SURVEY_INFO_CHANNEL_TIME_BUSY		NL80211_SURVEY_INFO_TIME_BUSY
#define NL80211_SURVEY_INFO_CHANNEL_TIME_EXT_BUSY	NL80211_SURVEY_INFO_TIME_EXT_BUSY
#define NL80211_SURVEY_INFO_CHANNEL_TIME_RX		NL80211_SURVEY_INFO_TIME_RX
#define NL80211_SURVEY_INFO_CHANNEL_TIME_TX		NL80211_SURVEY_INFO_TIME_TX
enum nl80211_mntr_flags {
	__NL80211_MNTR_FLAG_INVALID,
	NL80211_MNTR_FLAG_FCSFAIL,
	NL80211_MNTR_FLAG_PLCPFAIL,
	NL80211_MNTR_FLAG_CONTROL,
	NL80211_MNTR_FLAG_OTHER_BSS,
	NL80211_MNTR_FLAG_COOK_FRAMES,
	NL80211_MNTR_FLAG_ACTIVE,
	NL80211_MNTR_FLAG_SKIP_TX,
	__NL80211_MNTR_FLAG_AFTER_LAST,
	NL80211_MNTR_FLAG_MAX = __NL80211_MNTR_FLAG_AFTER_LAST - 1
};
enum nl80211_mesh_power_mode {
	NL80211_MESH_POWER_UNKNOWN,
	NL80211_MESH_POWER_ACTIVE,
	NL80211_MESH_POWER_LIGHT_SLEEP,
	NL80211_MESH_POWER_DEEP_SLEEP,
	__NL80211_MESH_POWER_AFTER_LAST,
	NL80211_MESH_POWER_MAX = __NL80211_MESH_POWER_AFTER_LAST - 1
};
enum nl80211_meshconf_params {
	__NL80211_MESHCONF_INVALID,
	NL80211_MESHCONF_RETRY_TIMEOUT,
	NL80211_MESHCONF_CONFIRM_TIMEOUT,
	NL80211_MESHCONF_HOLDING_TIMEOUT,
	NL80211_MESHCONF_MAX_PEER_LINKS,
	NL80211_MESHCONF_MAX_RETRIES,
	NL80211_MESHCONF_TTL,
	NL80211_MESHCONF_AUTO_OPEN_PLINKS,
	NL80211_MESHCONF_HWMP_MAX_PREQ_RETRIES,
	NL80211_MESHCONF_PATH_REFRESH_TIME,
	NL80211_MESHCONF_MIN_DISCOVERY_TIMEOUT,
	NL80211_MESHCONF_HWMP_ACTIVE_PATH_TIMEOUT,
	NL80211_MESHCONF_HWMP_PREQ_MIN_INTERVAL,
	NL80211_MESHCONF_HWMP_NET_DIAM_TRVS_TIME,
	NL80211_MESHCONF_HWMP_ROOTMODE,
	NL80211_MESHCONF_ELEMENT_TTL,
	NL80211_MESHCONF_HWMP_RANN_INTERVAL,
	NL80211_MESHCONF_GATE_ANNOUNCEMENTS,
	NL80211_MESHCONF_HWMP_PERR_MIN_INTERVAL,
	NL80211_MESHCONF_FORWARDING,
	NL80211_MESHCONF_RSSI_THRESHOLD,
	NL80211_MESHCONF_SYNC_OFFSET_MAX_NEIGHBOR,
	NL80211_MESHCONF_HT_OPMODE,
	NL80211_MESHCONF_HWMP_PATH_TO_ROOT_TIMEOUT,
	NL80211_MESHCONF_HWMP_ROOT_INTERVAL,
	NL80211_MESHCONF_HWMP_CONFIRMATION_INTERVAL,
	NL80211_MESHCONF_POWER_MODE,
	NL80211_MESHCONF_AWAKE_WINDOW,
	NL80211_MESHCONF_PLINK_TIMEOUT,
	NL80211_MESHCONF_CONNECTED_TO_GATE,
	NL80211_MESHCONF_NOLEARN,
	NL80211_MESHCONF_CONNECTED_TO_AS,
	__NL80211_MESHCONF_ATTR_AFTER_LAST,
	NL80211_MESHCONF_ATTR_MAX = __NL80211_MESHCONF_ATTR_AFTER_LAST - 1
};
enum nl80211_mesh_setup_params {
	__NL80211_MESH_SETUP_INVALID,
	NL80211_MESH_SETUP_ENABLE_VENDOR_PATH_SEL,
	NL80211_MESH_SETUP_ENABLE_VENDOR_METRIC,
	NL80211_MESH_SETUP_IE,
	NL80211_MESH_SETUP_USERSPACE_AUTH,
	NL80211_MESH_SETUP_USERSPACE_AMPE,
	NL80211_MESH_SETUP_ENABLE_VENDOR_SYNC,
	NL80211_MESH_SETUP_USERSPACE_MPM,
	NL80211_MESH_SETUP_AUTH_PROTOCOL,
	__NL80211_MESH_SETUP_ATTR_AFTER_LAST,
	NL80211_MESH_SETUP_ATTR_MAX = __NL80211_MESH_SETUP_ATTR_AFTER_LAST - 1
};
enum nl80211_txq_attr {
	__NL80211_TXQ_ATTR_INVALID,
	NL80211_TXQ_ATTR_AC,
	NL80211_TXQ_ATTR_TXOP,
	NL80211_TXQ_ATTR_CWMIN,
	NL80211_TXQ_ATTR_CWMAX,
	NL80211_TXQ_ATTR_AIFS,
	__NL80211_TXQ_ATTR_AFTER_LAST,
	NL80211_TXQ_ATTR_MAX = __NL80211_TXQ_ATTR_AFTER_LAST - 1
};
enum nl80211_ac {
	NL80211_AC_VO,
	NL80211_AC_VI,
	NL80211_AC_BE,
	NL80211_AC_BK,
	NL80211_NUM_ACS
};
#define NL80211_TXQ_ATTR_QUEUE	NL80211_TXQ_ATTR_AC
#define NL80211_TXQ_Q_VO	NL80211_AC_VO
#define NL80211_TXQ_Q_VI	NL80211_AC_VI
#define NL80211_TXQ_Q_BE	NL80211_AC_BE
#define NL80211_TXQ_Q_BK	NL80211_AC_BK
enum nl80211_channel_type {
	NL80211_CHAN_NO_HT,
	NL80211_CHAN_HT20,
	NL80211_CHAN_HT40MINUS,
	NL80211_CHAN_HT40PLUS
};
enum nl80211_key_mode {
	NL80211_KEY_RX_TX,
	NL80211_KEY_NO_TX,
	NL80211_KEY_SET_TX
};
enum nl80211_chan_width {
	NL80211_CHAN_WIDTH_20_NOHT,
	NL80211_CHAN_WIDTH_20,
	NL80211_CHAN_WIDTH_40,
	NL80211_CHAN_WIDTH_80,
	NL80211_CHAN_WIDTH_80P80,
	NL80211_CHAN_WIDTH_160,
	NL80211_CHAN_WIDTH_5,
	NL80211_CHAN_WIDTH_10,
	NL80211_CHAN_WIDTH_1,
	NL80211_CHAN_WIDTH_2,
	NL80211_CHAN_WIDTH_4,
	NL80211_CHAN_WIDTH_8,
	NL80211_CHAN_WIDTH_16,
	NL80211_CHAN_WIDTH_320,
};
enum nl80211_bss_scan_width {
	NL80211_BSS_CHAN_WIDTH_20,
	NL80211_BSS_CHAN_WIDTH_10,
	NL80211_BSS_CHAN_WIDTH_5,
	NL80211_BSS_CHAN_WIDTH_1,
	NL80211_BSS_CHAN_WIDTH_2,
};
enum nl80211_bss_use_for {
	NL80211_BSS_USE_FOR_NORMAL = 1 << 0,
	NL80211_BSS_USE_FOR_MLD_LINK = 1 << 1,
};
enum nl80211_bss_cannot_use_reasons {
	NL80211_BSS_CANNOT_USE_NSTR_NONPRIMARY	= 1 << 0,
	NL80211_BSS_CANNOT_USE_6GHZ_PWR_MISMATCH	= 1 << 1,
};
#define NL80211_BSS_CANNOT_USE_UHB_PWR_MISMATCH \
	NL80211_BSS_CANNOT_USE_6GHZ_PWR_MISMATCH
enum nl80211_bss {
	__NL80211_BSS_INVALID,
	NL80211_BSS_BSSID,
	NL80211_BSS_FREQUENCY,
	NL80211_BSS_TSF,
	NL80211_BSS_BEACON_INTERVAL,
	NL80211_BSS_CAPABILITY,
	NL80211_BSS_INFORMATION_ELEMENTS,
	NL80211_BSS_SIGNAL_MBM,
	NL80211_BSS_SIGNAL_UNSPEC,
	NL80211_BSS_STATUS,
	NL80211_BSS_SEEN_MS_AGO,
	NL80211_BSS_BEACON_IES,
	NL80211_BSS_CHAN_WIDTH,
	NL80211_BSS_BEACON_TSF,
	NL80211_BSS_PRESP_DATA,
	NL80211_BSS_LAST_SEEN_BOOTTIME,
	NL80211_BSS_PAD,
	NL80211_BSS_PARENT_TSF,
	NL80211_BSS_PARENT_BSSID,
	NL80211_BSS_CHAIN_SIGNAL,
	NL80211_BSS_FREQUENCY_OFFSET,
	NL80211_BSS_MLO_LINK_ID,
	NL80211_BSS_MLD_ADDR,
	NL80211_BSS_USE_FOR,
	NL80211_BSS_CANNOT_USE_REASONS,
	__NL80211_BSS_AFTER_LAST,
	NL80211_BSS_MAX = __NL80211_BSS_AFTER_LAST - 1
};
enum nl80211_bss_status {
	NL80211_BSS_STATUS_AUTHENTICATED,
	NL80211_BSS_STATUS_ASSOCIATED,
	NL80211_BSS_STATUS_IBSS_JOINED,
};
enum nl80211_auth_type {
	NL80211_AUTHTYPE_OPEN_SYSTEM,
	NL80211_AUTHTYPE_SHARED_KEY,
	NL80211_AUTHTYPE_FT,
	NL80211_AUTHTYPE_NETWORK_EAP,
	NL80211_AUTHTYPE_SAE,
	NL80211_AUTHTYPE_FILS_SK,
	NL80211_AUTHTYPE_FILS_SK_PFS,
	NL80211_AUTHTYPE_FILS_PK,
	NL80211_AUTHTYPE_EPPKE,
	__NL80211_AUTHTYPE_NUM,
	NL80211_AUTHTYPE_MAX = __NL80211_AUTHTYPE_NUM - 1,
	NL80211_AUTHTYPE_AUTOMATIC
};
enum nl80211_key_type {
	NL80211_KEYTYPE_GROUP,
	NL80211_KEYTYPE_PAIRWISE,
	NL80211_KEYTYPE_PEERKEY,
	NUM_NL80211_KEYTYPES
};
enum nl80211_mfp {
	NL80211_MFP_NO,
	NL80211_MFP_REQUIRED,
	NL80211_MFP_OPTIONAL,
};
enum nl80211_wpa_versions {
	NL80211_WPA_VERSION_1 = 1 << 0,
	NL80211_WPA_VERSION_2 = 1 << 1,
	NL80211_WPA_VERSION_3 = 1 << 2,
};
enum nl80211_key_default_types {
	__NL80211_KEY_DEFAULT_TYPE_INVALID,
	NL80211_KEY_DEFAULT_TYPE_UNICAST,
	NL80211_KEY_DEFAULT_TYPE_MULTICAST,
	NUM_NL80211_KEY_DEFAULT_TYPES
};
enum nl80211_key_attributes {
	__NL80211_KEY_INVALID,
	NL80211_KEY_DATA,
	NL80211_KEY_IDX,
	NL80211_KEY_CIPHER,
	NL80211_KEY_SEQ,
	NL80211_KEY_DEFAULT,
	NL80211_KEY_DEFAULT_MGMT,
	NL80211_KEY_TYPE,
	NL80211_KEY_DEFAULT_TYPES,
	NL80211_KEY_MODE,
	NL80211_KEY_DEFAULT_BEACON,
	__NL80211_KEY_AFTER_LAST,
	NL80211_KEY_MAX = __NL80211_KEY_AFTER_LAST - 1
};
enum nl80211_tx_rate_attributes {
	__NL80211_TXRATE_INVALID,
	NL80211_TXRATE_LEGACY,
	NL80211_TXRATE_HT,
	NL80211_TXRATE_VHT,
	NL80211_TXRATE_GI,
	NL80211_TXRATE_HE,
	NL80211_TXRATE_HE_GI,
	NL80211_TXRATE_HE_LTF,
	NL80211_TXRATE_EHT,
	NL80211_TXRATE_EHT_GI,
	NL80211_TXRATE_EHT_LTF,
	__NL80211_TXRATE_AFTER_LAST,
	NL80211_TXRATE_MAX = __NL80211_TXRATE_AFTER_LAST - 1
};
#define NL80211_TXRATE_MCS NL80211_TXRATE_HT
#define NL80211_VHT_NSS_MAX		8
struct nl80211_txrate_vht {
	__u16 mcs[NL80211_VHT_NSS_MAX];
};
#define NL80211_HE_NSS_MAX		8
struct nl80211_txrate_he {
	__u16 mcs[NL80211_HE_NSS_MAX];
};
enum nl80211_txrate_gi {
	NL80211_TXRATE_DEFAULT_GI,
	NL80211_TXRATE_FORCE_SGI,
	NL80211_TXRATE_FORCE_LGI,
};
#define NL80211_EHT_NSS_MAX             16
struct nl80211_txrate_eht {
	__u16 mcs[NL80211_EHT_NSS_MAX];
};
enum nl80211_band {
	NL80211_BAND_2GHZ,
	NL80211_BAND_5GHZ,
	NL80211_BAND_60GHZ,
	NL80211_BAND_6GHZ,
	NL80211_BAND_S1GHZ,
	NL80211_BAND_LC,
	NUM_NL80211_BANDS,
};
enum nl80211_ps_state {
	NL80211_PS_DISABLED,
	NL80211_PS_ENABLED,
};
enum nl80211_attr_cqm {
	__NL80211_ATTR_CQM_INVALID,
	NL80211_ATTR_CQM_RSSI_THOLD,
	NL80211_ATTR_CQM_RSSI_HYST,
	NL80211_ATTR_CQM_RSSI_THRESHOLD_EVENT,
	NL80211_ATTR_CQM_PKT_LOSS_EVENT,
	NL80211_ATTR_CQM_TXE_RATE,
	NL80211_ATTR_CQM_TXE_PKTS,
	NL80211_ATTR_CQM_TXE_INTVL,
	NL80211_ATTR_CQM_BEACON_LOSS_EVENT,
	NL80211_ATTR_CQM_RSSI_LEVEL,
	__NL80211_ATTR_CQM_AFTER_LAST,
	NL80211_ATTR_CQM_MAX = __NL80211_ATTR_CQM_AFTER_LAST - 1
};
enum nl80211_cqm_rssi_threshold_event {
	NL80211_CQM_RSSI_THRESHOLD_EVENT_LOW,
	NL80211_CQM_RSSI_THRESHOLD_EVENT_HIGH,
	NL80211_CQM_RSSI_BEACON_LOSS_EVENT,
};
enum nl80211_tx_power_setting {
	NL80211_TX_POWER_AUTOMATIC,
	NL80211_TX_POWER_LIMITED,
	NL80211_TX_POWER_FIXED,
};
enum nl80211_tid_config {
	NL80211_TID_CONFIG_ENABLE,
	NL80211_TID_CONFIG_DISABLE,
};
enum nl80211_tx_rate_setting {
	NL80211_TX_RATE_AUTOMATIC,
	NL80211_TX_RATE_LIMITED,
	NL80211_TX_RATE_FIXED,
};
enum nl80211_tid_config_attr {
	__NL80211_TID_CONFIG_ATTR_INVALID,
	NL80211_TID_CONFIG_ATTR_PAD,
	NL80211_TID_CONFIG_ATTR_VIF_SUPP,
	NL80211_TID_CONFIG_ATTR_PEER_SUPP,
	NL80211_TID_CONFIG_ATTR_OVERRIDE,
	NL80211_TID_CONFIG_ATTR_TIDS,
	NL80211_TID_CONFIG_ATTR_NOACK,
	NL80211_TID_CONFIG_ATTR_RETRY_SHORT,
	NL80211_TID_CONFIG_ATTR_RETRY_LONG,
	NL80211_TID_CONFIG_ATTR_AMPDU_CTRL,
	NL80211_TID_CONFIG_ATTR_RTSCTS_CTRL,
	NL80211_TID_CONFIG_ATTR_AMSDU_CTRL,
	NL80211_TID_CONFIG_ATTR_TX_RATE_TYPE,
	NL80211_TID_CONFIG_ATTR_TX_RATE,
	__NL80211_TID_CONFIG_ATTR_AFTER_LAST,
	NL80211_TID_CONFIG_ATTR_MAX = __NL80211_TID_CONFIG_ATTR_AFTER_LAST - 1
};
enum nl80211_packet_pattern_attr {
	__NL80211_PKTPAT_INVALID,
	NL80211_PKTPAT_MASK,
	NL80211_PKTPAT_PATTERN,
	NL80211_PKTPAT_OFFSET,
	NUM_NL80211_PKTPAT,
	MAX_NL80211_PKTPAT = NUM_NL80211_PKTPAT - 1,
};
struct nl80211_pattern_support {
	__u32 max_patterns;
	__u32 min_pattern_len;
	__u32 max_pattern_len;
	__u32 max_pkt_offset;
} __attribute__((packed));
#define __NL80211_WOWLAN_PKTPAT_INVALID __NL80211_PKTPAT_INVALID
#define NL80211_WOWLAN_PKTPAT_MASK NL80211_PKTPAT_MASK
#define NL80211_WOWLAN_PKTPAT_PATTERN NL80211_PKTPAT_PATTERN
#define NL80211_WOWLAN_PKTPAT_OFFSET NL80211_PKTPAT_OFFSET
#define NUM_NL80211_WOWLAN_PKTPAT NUM_NL80211_PKTPAT
#define MAX_NL80211_WOWLAN_PKTPAT MAX_NL80211_PKTPAT
#define nl80211_wowlan_pattern_support nl80211_pattern_support
enum nl80211_wowlan_triggers {
	__NL80211_WOWLAN_TRIG_INVALID,
	NL80211_WOWLAN_TRIG_ANY,
	NL80211_WOWLAN_TRIG_DISCONNECT,
	NL80211_WOWLAN_TRIG_MAGIC_PKT,
	NL80211_WOWLAN_TRIG_PKT_PATTERN,
	NL80211_WOWLAN_TRIG_GTK_REKEY_SUPPORTED,
	NL80211_WOWLAN_TRIG_GTK_REKEY_FAILURE,
	NL80211_WOWLAN_TRIG_EAP_IDENT_REQUEST,
	NL80211_WOWLAN_TRIG_4WAY_HANDSHAKE,
	NL80211_WOWLAN_TRIG_RFKILL_RELEASE,
	NL80211_WOWLAN_TRIG_WAKEUP_PKT_80211,
	NL80211_WOWLAN_TRIG_WAKEUP_PKT_80211_LEN,
	NL80211_WOWLAN_TRIG_WAKEUP_PKT_8023,
	NL80211_WOWLAN_TRIG_WAKEUP_PKT_8023_LEN,
	NL80211_WOWLAN_TRIG_TCP_CONNECTION,
	NL80211_WOWLAN_TRIG_WAKEUP_TCP_MATCH,
	NL80211_WOWLAN_TRIG_WAKEUP_TCP_CONNLOST,
	NL80211_WOWLAN_TRIG_WAKEUP_TCP_NOMORETOKENS,
	NL80211_WOWLAN_TRIG_NET_DETECT,
	NL80211_WOWLAN_TRIG_NET_DETECT_RESULTS,
	NL80211_WOWLAN_TRIG_UNPROTECTED_DEAUTH_DISASSOC,
	NUM_NL80211_WOWLAN_TRIG,
	MAX_NL80211_WOWLAN_TRIG = NUM_NL80211_WOWLAN_TRIG - 1
};
struct nl80211_wowlan_tcp_data_seq {
	__u32 start, offset, len;
};
struct nl80211_wowlan_tcp_data_token {
	__u32 offset, len;
	__u8 token_stream[];
};
struct nl80211_wowlan_tcp_data_token_feature {
	__u32 min_len, max_len, bufsize;
};
enum nl80211_wowlan_tcp_attrs {
	__NL80211_WOWLAN_TCP_INVALID,
	NL80211_WOWLAN_TCP_SRC_IPV4,
	NL80211_WOWLAN_TCP_DST_IPV4,
	NL80211_WOWLAN_TCP_DST_MAC,
	NL80211_WOWLAN_TCP_SRC_PORT,
	NL80211_WOWLAN_TCP_DST_PORT,
	NL80211_WOWLAN_TCP_DATA_PAYLOAD,
	NL80211_WOWLAN_TCP_DATA_PAYLOAD_SEQ,
	NL80211_WOWLAN_TCP_DATA_PAYLOAD_TOKEN,
	NL80211_WOWLAN_TCP_DATA_INTERVAL,
	NL80211_WOWLAN_TCP_WAKE_PAYLOAD,
	NL80211_WOWLAN_TCP_WAKE_MASK,
	NUM_NL80211_WOWLAN_TCP,
	MAX_NL80211_WOWLAN_TCP = NUM_NL80211_WOWLAN_TCP - 1
};
struct nl80211_coalesce_rule_support {
	__u32 max_rules;
	struct nl80211_pattern_support pat;
	__u32 max_delay;
} __attribute__((packed));
enum nl80211_attr_coalesce_rule {
	__NL80211_COALESCE_RULE_INVALID,
	NL80211_ATTR_COALESCE_RULE_DELAY,
	NL80211_ATTR_COALESCE_RULE_CONDITION,
	NL80211_ATTR_COALESCE_RULE_PKT_PATTERN,
	NUM_NL80211_ATTR_COALESCE_RULE,
	NL80211_ATTR_COALESCE_RULE_MAX = NUM_NL80211_ATTR_COALESCE_RULE - 1
};
enum nl80211_coalesce_condition {
	NL80211_COALESCE_CONDITION_MATCH,
	NL80211_COALESCE_CONDITION_NO_MATCH
};
enum nl80211_iface_limit_attrs {
	NL80211_IFACE_LIMIT_UNSPEC,
	NL80211_IFACE_LIMIT_MAX,
	NL80211_IFACE_LIMIT_TYPES,
	NUM_NL80211_IFACE_LIMIT,
	MAX_NL80211_IFACE_LIMIT = NUM_NL80211_IFACE_LIMIT - 1
};
enum nl80211_if_combination_attrs {
	NL80211_IFACE_COMB_UNSPEC,
	NL80211_IFACE_COMB_LIMITS,
	NL80211_IFACE_COMB_MAXNUM,
	NL80211_IFACE_COMB_STA_AP_BI_MATCH,
	NL80211_IFACE_COMB_NUM_CHANNELS,
	NL80211_IFACE_COMB_RADAR_DETECT_WIDTHS,
	NL80211_IFACE_COMB_RADAR_DETECT_REGIONS,
	NL80211_IFACE_COMB_BI_MIN_GCD,
	NUM_NL80211_IFACE_COMB,
	MAX_NL80211_IFACE_COMB = NUM_NL80211_IFACE_COMB - 1
};
enum nl80211_plink_state {
	NL80211_PLINK_LISTEN,
	NL80211_PLINK_OPN_SNT,
	NL80211_PLINK_OPN_RCVD,
	NL80211_PLINK_CNF_RCVD,
	NL80211_PLINK_ESTAB,
	NL80211_PLINK_HOLDING,
	NL80211_PLINK_BLOCKED,
	NUM_NL80211_PLINK_STATES,
	MAX_NL80211_PLINK_STATES = NUM_NL80211_PLINK_STATES - 1
};
enum nl80211_plink_action {
	NL80211_PLINK_ACTION_NO_ACTION,
	NL80211_PLINK_ACTION_OPEN,
	NL80211_PLINK_ACTION_BLOCK,
	NUM_NL80211_PLINK_ACTIONS,
};
#define NL80211_KCK_LEN			16
#define NL80211_KEK_LEN			16
#define NL80211_KCK_EXT_LEN		24
#define NL80211_KEK_EXT_LEN		32
#define NL80211_KCK_EXT_LEN_32		32
#define NL80211_REPLAY_CTR_LEN		8
enum nl80211_rekey_data {
	__NL80211_REKEY_DATA_INVALID,
	NL80211_REKEY_DATA_KEK,
	NL80211_REKEY_DATA_KCK,
	NL80211_REKEY_DATA_REPLAY_CTR,
	NL80211_REKEY_DATA_AKM,
	NUM_NL80211_REKEY_DATA,
	MAX_NL80211_REKEY_DATA = NUM_NL80211_REKEY_DATA - 1
};
enum nl80211_hidden_ssid {
	NL80211_HIDDEN_SSID_NOT_IN_USE,
	NL80211_HIDDEN_SSID_ZERO_LEN,
	NL80211_HIDDEN_SSID_ZERO_CONTENTS
};
enum nl80211_sta_wme_attr {
	__NL80211_STA_WME_INVALID,
	NL80211_STA_WME_UAPSD_QUEUES,
	NL80211_STA_WME_MAX_SP,
	__NL80211_STA_WME_AFTER_LAST,
	NL80211_STA_WME_MAX = __NL80211_STA_WME_AFTER_LAST - 1
};
enum nl80211_pmksa_candidate_attr {
	__NL80211_PMKSA_CANDIDATE_INVALID,
	NL80211_PMKSA_CANDIDATE_INDEX,
	NL80211_PMKSA_CANDIDATE_BSSID,
	NL80211_PMKSA_CANDIDATE_PREAUTH,
	NUM_NL80211_PMKSA_CANDIDATE,
	MAX_NL80211_PMKSA_CANDIDATE = NUM_NL80211_PMKSA_CANDIDATE - 1
};
enum nl80211_tdls_operation {
	NL80211_TDLS_DISCOVERY_REQ,
	NL80211_TDLS_SETUP,
	NL80211_TDLS_TEARDOWN,
	NL80211_TDLS_ENABLE_LINK,
	NL80211_TDLS_DISABLE_LINK,
};
enum nl80211_ap_sme_features {
	NL80211_AP_SME_SA_QUERY_OFFLOAD		= 1 << 0,
};
enum nl80211_feature_flags {
	NL80211_FEATURE_SK_TX_STATUS			= 1 << 0,
	NL80211_FEATURE_HT_IBSS				= 1 << 1,
	NL80211_FEATURE_INACTIVITY_TIMER		= 1 << 2,
	NL80211_FEATURE_CELL_BASE_REG_HINTS		= 1 << 3,
	NL80211_FEATURE_P2P_DEVICE_NEEDS_CHANNEL	= 1 << 4,
	NL80211_FEATURE_SAE				= 1 << 5,
	NL80211_FEATURE_LOW_PRIORITY_SCAN		= 1 << 6,
	NL80211_FEATURE_SCAN_FLUSH			= 1 << 7,
	NL80211_FEATURE_AP_SCAN				= 1 << 8,
	NL80211_FEATURE_VIF_TXPOWER			= 1 << 9,
	NL80211_FEATURE_NEED_OBSS_SCAN			= 1 << 10,
	NL80211_FEATURE_P2P_GO_CTWIN			= 1 << 11,
	NL80211_FEATURE_P2P_GO_OPPPS			= 1 << 12,
	NL80211_FEATURE_ADVERTISE_CHAN_LIMITS		= 1 << 14,
	NL80211_FEATURE_FULL_AP_CLIENT_STATE		= 1 << 15,
	NL80211_FEATURE_USERSPACE_MPM			= 1 << 16,
	NL80211_FEATURE_ACTIVE_MONITOR			= 1 << 17,
	NL80211_FEATURE_AP_MODE_CHAN_WIDTH_CHANGE	= 1 << 18,
	NL80211_FEATURE_DS_PARAM_SET_IE_IN_PROBES	= 1 << 19,
	NL80211_FEATURE_WFA_TPC_IE_IN_PROBES		= 1 << 20,
	NL80211_FEATURE_QUIET				= 1 << 21,
	NL80211_FEATURE_TX_POWER_INSERTION		= 1 << 22,
	NL80211_FEATURE_ACKTO_ESTIMATION		= 1 << 23,
	NL80211_FEATURE_STATIC_SMPS			= 1 << 24,
	NL80211_FEATURE_DYNAMIC_SMPS			= 1 << 25,
	NL80211_FEATURE_SUPPORTS_WMM_ADMISSION		= 1 << 26,
	NL80211_FEATURE_MAC_ON_CREATE			= 1 << 27,
	NL80211_FEATURE_TDLS_CHANNEL_SWITCH		= 1 << 28,
	NL80211_FEATURE_SCAN_RANDOM_MAC_ADDR		= 1 << 29,
	NL80211_FEATURE_SCHED_SCAN_RANDOM_MAC_ADDR	= 1 << 30,
	NL80211_FEATURE_ND_RANDOM_MAC_ADDR		= 1U << 31,
};
enum nl80211_ext_feature_index {
	NL80211_EXT_FEATURE_VHT_IBSS,
	NL80211_EXT_FEATURE_RRM,
	NL80211_EXT_FEATURE_MU_MIMO_AIR_SNIFFER,
	NL80211_EXT_FEATURE_SCAN_START_TIME,
	NL80211_EXT_FEATURE_BSS_PARENT_TSF,
	NL80211_EXT_FEATURE_SET_SCAN_DWELL,
	NL80211_EXT_FEATURE_BEACON_RATE_LEGACY,
	NL80211_EXT_FEATURE_BEACON_RATE_HT,
	NL80211_EXT_FEATURE_BEACON_RATE_VHT,
	NL80211_EXT_FEATURE_FILS_STA,
	NL80211_EXT_FEATURE_MGMT_TX_RANDOM_TA,
	NL80211_EXT_FEATURE_MGMT_TX_RANDOM_TA_CONNECTED,
	NL80211_EXT_FEATURE_SCHED_SCAN_RELATIVE_RSSI,
	NL80211_EXT_FEATURE_CQM_RSSI_LIST,
	NL80211_EXT_FEATURE_FILS_SK_OFFLOAD,
	NL80211_EXT_FEATURE_4WAY_HANDSHAKE_STA_PSK,
	NL80211_EXT_FEATURE_4WAY_HANDSHAKE_STA_1X,
	NL80211_EXT_FEATURE_FILS_MAX_CHANNEL_TIME,
	NL80211_EXT_FEATURE_ACCEPT_BCAST_PROBE_RESP,
	NL80211_EXT_FEATURE_OCE_PROBE_REQ_HIGH_TX_RATE,
	NL80211_EXT_FEATURE_OCE_PROBE_REQ_DEFERRAL_SUPPRESSION,
	NL80211_EXT_FEATURE_MFP_OPTIONAL,
	NL80211_EXT_FEATURE_LOW_SPAN_SCAN,
	NL80211_EXT_FEATURE_LOW_POWER_SCAN,
	NL80211_EXT_FEATURE_HIGH_ACCURACY_SCAN,
	NL80211_EXT_FEATURE_DFS_OFFLOAD,
	NL80211_EXT_FEATURE_CONTROL_PORT_OVER_NL80211,
	NL80211_EXT_FEATURE_ACK_SIGNAL_SUPPORT,
	NL80211_EXT_FEATURE_DATA_ACK_SIGNAL_SUPPORT = NL80211_EXT_FEATURE_ACK_SIGNAL_SUPPORT,
	NL80211_EXT_FEATURE_TXQS,
	NL80211_EXT_FEATURE_SCAN_RANDOM_SN,
	NL80211_EXT_FEATURE_SCAN_MIN_PREQ_CONTENT,
	NL80211_EXT_FEATURE_CAN_REPLACE_PTK0,
	NL80211_EXT_FEATURE_ENABLE_FTM_RESPONDER,
	NL80211_EXT_FEATURE_AIRTIME_FAIRNESS,
	NL80211_EXT_FEATURE_AP_PMKSA_CACHING,
	NL80211_EXT_FEATURE_SCHED_SCAN_BAND_SPECIFIC_RSSI_THOLD,  
	NL80211_EXT_FEATURE_EXT_KEY_ID,
	NL80211_EXT_FEATURE_STA_TX_PWR,
	NL80211_EXT_FEATURE_SAE_OFFLOAD,
	NL80211_EXT_FEATURE_VLAN_OFFLOAD,
	NL80211_EXT_FEATURE_AQL,
	NL80211_EXT_FEATURE_BEACON_PROTECTION,
	NL80211_EXT_FEATURE_CONTROL_PORT_NO_PREAUTH,
	NL80211_EXT_FEATURE_PROTECTED_TWT,
	NL80211_EXT_FEATURE_DEL_IBSS_STA,
	NL80211_EXT_FEATURE_MULTICAST_REGISTRATIONS,
	NL80211_EXT_FEATURE_BEACON_PROTECTION_CLIENT,
	NL80211_EXT_FEATURE_SCAN_FREQ_KHZ,
	NL80211_EXT_FEATURE_CONTROL_PORT_OVER_NL80211_TX_STATUS,
	NL80211_EXT_FEATURE_OPERATING_CHANNEL_VALIDATION,
	NL80211_EXT_FEATURE_4WAY_HANDSHAKE_AP_PSK,
	NL80211_EXT_FEATURE_SAE_OFFLOAD_AP,
	NL80211_EXT_FEATURE_FILS_DISCOVERY,
	NL80211_EXT_FEATURE_UNSOL_BCAST_PROBE_RESP,
	NL80211_EXT_FEATURE_BEACON_RATE_HE,
	NL80211_EXT_FEATURE_SECURE_LTF,
	NL80211_EXT_FEATURE_SECURE_RTT,
	NL80211_EXT_FEATURE_PROT_RANGE_NEGO_AND_MEASURE,
	NL80211_EXT_FEATURE_BSS_COLOR,
	NL80211_EXT_FEATURE_FILS_CRYPTO_OFFLOAD,
	NL80211_EXT_FEATURE_RADAR_BACKGROUND,
	NL80211_EXT_FEATURE_POWERED_ADDR_CHANGE,
	NL80211_EXT_FEATURE_PUNCT,
	NL80211_EXT_FEATURE_SECURE_NAN,
	NL80211_EXT_FEATURE_AUTH_AND_DEAUTH_RANDOM_TA,
	NL80211_EXT_FEATURE_OWE_OFFLOAD,
	NL80211_EXT_FEATURE_OWE_OFFLOAD_AP,
	NL80211_EXT_FEATURE_DFS_CONCURRENT,
	NL80211_EXT_FEATURE_SPP_AMSDU_SUPPORT,
	NL80211_EXT_FEATURE_BEACON_RATE_EHT,
	NL80211_EXT_FEATURE_EPPKE,
	NL80211_EXT_FEATURE_ASSOC_FRAME_ENCRYPTION,
	NUM_NL80211_EXT_FEATURES,
	MAX_NL80211_EXT_FEATURES = NUM_NL80211_EXT_FEATURES - 1
};
enum nl80211_probe_resp_offload_support_attr {
	NL80211_PROBE_RESP_OFFLOAD_SUPPORT_WPS =	1<<0,
	NL80211_PROBE_RESP_OFFLOAD_SUPPORT_WPS2 =	1<<1,
	NL80211_PROBE_RESP_OFFLOAD_SUPPORT_P2P =	1<<2,
	NL80211_PROBE_RESP_OFFLOAD_SUPPORT_80211U =	1<<3,
};
enum nl80211_connect_failed_reason {
	NL80211_CONN_FAIL_MAX_CLIENTS,
	NL80211_CONN_FAIL_BLOCKED_CLIENT,
};
enum nl80211_timeout_reason {
	NL80211_TIMEOUT_UNSPECIFIED,
	NL80211_TIMEOUT_SCAN,
	NL80211_TIMEOUT_AUTH,
	NL80211_TIMEOUT_ASSOC,
};
enum nl80211_scan_flags {
	NL80211_SCAN_FLAG_LOW_PRIORITY				= 1<<0,
	NL80211_SCAN_FLAG_FLUSH					= 1<<1,
	NL80211_SCAN_FLAG_AP					= 1<<2,
	NL80211_SCAN_FLAG_RANDOM_ADDR				= 1<<3,
	NL80211_SCAN_FLAG_FILS_MAX_CHANNEL_TIME			= 1<<4,
	NL80211_SCAN_FLAG_ACCEPT_BCAST_PROBE_RESP		= 1<<5,
	NL80211_SCAN_FLAG_OCE_PROBE_REQ_HIGH_TX_RATE		= 1<<6,
	NL80211_SCAN_FLAG_OCE_PROBE_REQ_DEFERRAL_SUPPRESSION	= 1<<7,
	NL80211_SCAN_FLAG_LOW_SPAN				= 1<<8,
	NL80211_SCAN_FLAG_LOW_POWER				= 1<<9,
	NL80211_SCAN_FLAG_HIGH_ACCURACY				= 1<<10,
	NL80211_SCAN_FLAG_RANDOM_SN				= 1<<11,
	NL80211_SCAN_FLAG_MIN_PREQ_CONTENT			= 1<<12,
	NL80211_SCAN_FLAG_FREQ_KHZ				= 1<<13,
	NL80211_SCAN_FLAG_COLOCATED_6GHZ			= 1<<14,
};
enum nl80211_acl_policy {
	NL80211_ACL_POLICY_ACCEPT_UNLESS_LISTED,
	NL80211_ACL_POLICY_DENY_UNLESS_LISTED,
};
enum nl80211_smps_mode {
	NL80211_SMPS_OFF,
	NL80211_SMPS_STATIC,
	NL80211_SMPS_DYNAMIC,
	__NL80211_SMPS_AFTER_LAST,
	NL80211_SMPS_MAX = __NL80211_SMPS_AFTER_LAST - 1
};
enum nl80211_radar_event {
	NL80211_RADAR_DETECTED,
	NL80211_RADAR_CAC_FINISHED,
	NL80211_RADAR_CAC_ABORTED,
	NL80211_RADAR_NOP_FINISHED,
	NL80211_RADAR_PRE_CAC_EXPIRED,
	NL80211_RADAR_CAC_STARTED,
};
enum nl80211_dfs_state {
	NL80211_DFS_USABLE,
	NL80211_DFS_UNAVAILABLE,
	NL80211_DFS_AVAILABLE,
};
enum nl80211_protocol_features {
	NL80211_PROTOCOL_FEATURE_SPLIT_WIPHY_DUMP =	1 << 0,
};
enum nl80211_crit_proto_id {
	NL80211_CRIT_PROTO_UNSPEC,
	NL80211_CRIT_PROTO_DHCP,
	NL80211_CRIT_PROTO_EAPOL,
	NL80211_CRIT_PROTO_APIPA,
	NUM_NL80211_CRIT_PROTO
};
#define NL80211_CRIT_PROTO_MAX_DURATION		5000  
enum nl80211_rxmgmt_flags {
	NL80211_RXMGMT_FLAG_ANSWERED = 1 << 0,
	NL80211_RXMGMT_FLAG_EXTERNAL_AUTH = 1 << 1,
};
#define NL80211_VENDOR_ID_IS_LINUX	0x80000000
struct nl80211_vendor_cmd_info {
	__u32 vendor_id;
	__u32 subcmd;
};
enum nl80211_tdls_peer_capability {
	NL80211_TDLS_PEER_HT = 1<<0,
	NL80211_TDLS_PEER_VHT = 1<<1,
	NL80211_TDLS_PEER_WMM = 1<<2,
	NL80211_TDLS_PEER_HE = 1<<3,
};
enum nl80211_sched_scan_plan {
	__NL80211_SCHED_SCAN_PLAN_INVALID,
	NL80211_SCHED_SCAN_PLAN_INTERVAL,
	NL80211_SCHED_SCAN_PLAN_ITERATIONS,
	__NL80211_SCHED_SCAN_PLAN_AFTER_LAST,
	NL80211_SCHED_SCAN_PLAN_MAX =
		__NL80211_SCHED_SCAN_PLAN_AFTER_LAST - 1
};
struct nl80211_bss_select_rssi_adjust {
	__u8 band;
	__s8 delta;
} __attribute__((packed));
enum nl80211_bss_select_attr {
	__NL80211_BSS_SELECT_ATTR_INVALID,
	NL80211_BSS_SELECT_ATTR_RSSI,
	NL80211_BSS_SELECT_ATTR_BAND_PREF,
	NL80211_BSS_SELECT_ATTR_RSSI_ADJUST,
	__NL80211_BSS_SELECT_ATTR_AFTER_LAST,
	NL80211_BSS_SELECT_ATTR_MAX = __NL80211_BSS_SELECT_ATTR_AFTER_LAST - 1
};
enum nl80211_nan_function_type {
	NL80211_NAN_FUNC_PUBLISH,
	NL80211_NAN_FUNC_SUBSCRIBE,
	NL80211_NAN_FUNC_FOLLOW_UP,
	__NL80211_NAN_FUNC_TYPE_AFTER_LAST,
	NL80211_NAN_FUNC_MAX_TYPE = __NL80211_NAN_FUNC_TYPE_AFTER_LAST - 1,
};
enum nl80211_nan_publish_type {
	NL80211_NAN_SOLICITED_PUBLISH = 1 << 0,
	NL80211_NAN_UNSOLICITED_PUBLISH = 1 << 1,
};
enum nl80211_nan_func_term_reason {
	NL80211_NAN_FUNC_TERM_REASON_USER_REQUEST,
	NL80211_NAN_FUNC_TERM_REASON_TTL_EXPIRED,
	NL80211_NAN_FUNC_TERM_REASON_ERROR,
};
#define NL80211_NAN_FUNC_SERVICE_ID_LEN 6
#define NL80211_NAN_FUNC_SERVICE_SPEC_INFO_MAX_LEN 0xff
#define NL80211_NAN_FUNC_SRF_MAX_LEN 0xff
enum nl80211_nan_func_attributes {
	__NL80211_NAN_FUNC_INVALID,
	NL80211_NAN_FUNC_TYPE,
	NL80211_NAN_FUNC_SERVICE_ID,
	NL80211_NAN_FUNC_PUBLISH_TYPE,
	NL80211_NAN_FUNC_PUBLISH_BCAST,
	NL80211_NAN_FUNC_SUBSCRIBE_ACTIVE,
	NL80211_NAN_FUNC_FOLLOW_UP_ID,
	NL80211_NAN_FUNC_FOLLOW_UP_REQ_ID,
	NL80211_NAN_FUNC_FOLLOW_UP_DEST,
	NL80211_NAN_FUNC_CLOSE_RANGE,
	NL80211_NAN_FUNC_TTL,
	NL80211_NAN_FUNC_SERVICE_INFO,
	NL80211_NAN_FUNC_SRF,
	NL80211_NAN_FUNC_RX_MATCH_FILTER,
	NL80211_NAN_FUNC_TX_MATCH_FILTER,
	NL80211_NAN_FUNC_INSTANCE_ID,
	NL80211_NAN_FUNC_TERM_REASON,
	NUM_NL80211_NAN_FUNC_ATTR,
	NL80211_NAN_FUNC_ATTR_MAX = NUM_NL80211_NAN_FUNC_ATTR - 1
};
enum nl80211_nan_srf_attributes {
	__NL80211_NAN_SRF_INVALID,
	NL80211_NAN_SRF_INCLUDE,
	NL80211_NAN_SRF_BF,
	NL80211_NAN_SRF_BF_IDX,
	NL80211_NAN_SRF_MAC_ADDRS,
	NUM_NL80211_NAN_SRF_ATTR,
	NL80211_NAN_SRF_ATTR_MAX = NUM_NL80211_NAN_SRF_ATTR - 1,
};
enum nl80211_nan_match_attributes {
	__NL80211_NAN_MATCH_INVALID,
	NL80211_NAN_MATCH_FUNC_LOCAL,
	NL80211_NAN_MATCH_FUNC_PEER,
	NUM_NL80211_NAN_MATCH_ATTR,
	NL80211_NAN_MATCH_ATTR_MAX = NUM_NL80211_NAN_MATCH_ATTR - 1
};
enum nl80211_nan_band_conf_attributes {
	__NL80211_NAN_BAND_CONF_INVALID,
	NL80211_NAN_BAND_CONF_BAND,
	NL80211_NAN_BAND_CONF_FREQ,
	NL80211_NAN_BAND_CONF_RSSI_CLOSE,
	NL80211_NAN_BAND_CONF_RSSI_MIDDLE,
	NL80211_NAN_BAND_CONF_WAKE_DW,
	NL80211_NAN_BAND_CONF_DISABLE_SCAN,
	NUM_NL80211_NAN_BAND_CONF_ATTR,
	NL80211_NAN_BAND_CONF_ATTR_MAX = NUM_NL80211_NAN_BAND_CONF_ATTR - 1,
};
enum nl80211_nan_conf_attributes {
	__NL80211_NAN_CONF_INVALID,
	NL80211_NAN_CONF_CLUSTER_ID,
	NL80211_NAN_CONF_EXTRA_ATTRS,
	NL80211_NAN_CONF_VENDOR_ELEMS,
	NL80211_NAN_CONF_BAND_CONFIGS,
	NL80211_NAN_CONF_SCAN_PERIOD,
	NL80211_NAN_CONF_SCAN_DWELL_TIME,
	NL80211_NAN_CONF_DISCOVERY_BEACON_INTERVAL,
	NL80211_NAN_CONF_NOTIFY_DW,
	NUM_NL80211_NAN_CONF_ATTR,
	NL80211_NAN_CONF_ATTR_MAX = NUM_NL80211_NAN_CONF_ATTR - 1,
};
enum nl80211_external_auth_action {
	NL80211_EXTERNAL_AUTH_START,
	NL80211_EXTERNAL_AUTH_ABORT,
};
enum nl80211_ftm_responder_attributes {
	__NL80211_FTM_RESP_ATTR_INVALID,
	NL80211_FTM_RESP_ATTR_ENABLED,
	NL80211_FTM_RESP_ATTR_LCI,
	NL80211_FTM_RESP_ATTR_CIVICLOC,
	__NL80211_FTM_RESP_ATTR_LAST,
	NL80211_FTM_RESP_ATTR_MAX = __NL80211_FTM_RESP_ATTR_LAST - 1,
};
enum nl80211_ftm_responder_stats {
	__NL80211_FTM_STATS_INVALID,
	NL80211_FTM_STATS_SUCCESS_NUM,
	NL80211_FTM_STATS_PARTIAL_NUM,
	NL80211_FTM_STATS_FAILED_NUM,
	NL80211_FTM_STATS_ASAP_NUM,
	NL80211_FTM_STATS_NON_ASAP_NUM,
	NL80211_FTM_STATS_TOTAL_DURATION_MSEC,
	NL80211_FTM_STATS_UNKNOWN_TRIGGERS_NUM,
	NL80211_FTM_STATS_RESCHEDULE_REQUESTS_NUM,
	NL80211_FTM_STATS_OUT_OF_WINDOW_TRIGGERS_NUM,
	NL80211_FTM_STATS_PAD,
	__NL80211_FTM_STATS_AFTER_LAST,
	NL80211_FTM_STATS_MAX = __NL80211_FTM_STATS_AFTER_LAST - 1
};
enum nl80211_preamble {
	NL80211_PREAMBLE_LEGACY,
	NL80211_PREAMBLE_HT,
	NL80211_PREAMBLE_VHT,
	NL80211_PREAMBLE_DMG,
	NL80211_PREAMBLE_HE,
};
enum nl80211_peer_measurement_type {
	NL80211_PMSR_TYPE_INVALID,
	NL80211_PMSR_TYPE_FTM,
	NUM_NL80211_PMSR_TYPES,
	NL80211_PMSR_TYPE_MAX = NUM_NL80211_PMSR_TYPES - 1
};
enum nl80211_peer_measurement_status {
	NL80211_PMSR_STATUS_SUCCESS,
	NL80211_PMSR_STATUS_REFUSED,
	NL80211_PMSR_STATUS_TIMEOUT,
	NL80211_PMSR_STATUS_FAILURE,
};
enum nl80211_peer_measurement_req {
	__NL80211_PMSR_REQ_ATTR_INVALID,
	NL80211_PMSR_REQ_ATTR_DATA,
	NL80211_PMSR_REQ_ATTR_GET_AP_TSF,
	NUM_NL80211_PMSR_REQ_ATTRS,
	NL80211_PMSR_REQ_ATTR_MAX = NUM_NL80211_PMSR_REQ_ATTRS - 1
};
enum nl80211_peer_measurement_resp {
	__NL80211_PMSR_RESP_ATTR_INVALID,
	NL80211_PMSR_RESP_ATTR_DATA,
	NL80211_PMSR_RESP_ATTR_STATUS,
	NL80211_PMSR_RESP_ATTR_HOST_TIME,
	NL80211_PMSR_RESP_ATTR_AP_TSF,
	NL80211_PMSR_RESP_ATTR_FINAL,
	NL80211_PMSR_RESP_ATTR_PAD,
	NUM_NL80211_PMSR_RESP_ATTRS,
	NL80211_PMSR_RESP_ATTR_MAX = NUM_NL80211_PMSR_RESP_ATTRS - 1
};
enum nl80211_peer_measurement_peer_attrs {
	__NL80211_PMSR_PEER_ATTR_INVALID,
	NL80211_PMSR_PEER_ATTR_ADDR,
	NL80211_PMSR_PEER_ATTR_CHAN,
	NL80211_PMSR_PEER_ATTR_REQ,
	NL80211_PMSR_PEER_ATTR_RESP,
	NUM_NL80211_PMSR_PEER_ATTRS,
	NL80211_PMSR_PEER_ATTR_MAX = NUM_NL80211_PMSR_PEER_ATTRS - 1,
};
enum nl80211_peer_measurement_attrs {
	__NL80211_PMSR_ATTR_INVALID,
	NL80211_PMSR_ATTR_MAX_PEERS,
	NL80211_PMSR_ATTR_REPORT_AP_TSF,
	NL80211_PMSR_ATTR_RANDOMIZE_MAC_ADDR,
	NL80211_PMSR_ATTR_TYPE_CAPA,
	NL80211_PMSR_ATTR_PEERS,
	NUM_NL80211_PMSR_ATTR,
	NL80211_PMSR_ATTR_MAX = NUM_NL80211_PMSR_ATTR - 1
};
enum nl80211_peer_measurement_ftm_capa {
	__NL80211_PMSR_FTM_CAPA_ATTR_INVALID,
	NL80211_PMSR_FTM_CAPA_ATTR_ASAP,
	NL80211_PMSR_FTM_CAPA_ATTR_NON_ASAP,
	NL80211_PMSR_FTM_CAPA_ATTR_REQ_LCI,
	NL80211_PMSR_FTM_CAPA_ATTR_REQ_CIVICLOC,
	NL80211_PMSR_FTM_CAPA_ATTR_PREAMBLES,
	NL80211_PMSR_FTM_CAPA_ATTR_BANDWIDTHS,
	NL80211_PMSR_FTM_CAPA_ATTR_MAX_BURSTS_EXPONENT,
	NL80211_PMSR_FTM_CAPA_ATTR_MAX_FTMS_PER_BURST,
	NL80211_PMSR_FTM_CAPA_ATTR_TRIGGER_BASED,
	NL80211_PMSR_FTM_CAPA_ATTR_NON_TRIGGER_BASED,
	NL80211_PMSR_FTM_CAPA_ATTR_6GHZ_SUPPORT,
	NL80211_PMSR_FTM_CAPA_ATTR_MAX_TX_LTF_REP,
	NL80211_PMSR_FTM_CAPA_ATTR_MAX_RX_LTF_REP,
	NL80211_PMSR_FTM_CAPA_ATTR_MAX_TX_STS,
	NL80211_PMSR_FTM_CAPA_ATTR_MAX_RX_STS,
	NL80211_PMSR_FTM_CAPA_ATTR_MAX_TOTAL_LTF_TX,
	NL80211_PMSR_FTM_CAPA_ATTR_MAX_TOTAL_LTF_RX,
	NL80211_PMSR_FTM_CAPA_ATTR_RSTA_SUPPORT,
	NUM_NL80211_PMSR_FTM_CAPA_ATTR,
	NL80211_PMSR_FTM_CAPA_ATTR_MAX = NUM_NL80211_PMSR_FTM_CAPA_ATTR - 1
};
enum nl80211_peer_measurement_ftm_req {
	__NL80211_PMSR_FTM_REQ_ATTR_INVALID,
	NL80211_PMSR_FTM_REQ_ATTR_ASAP,
	NL80211_PMSR_FTM_REQ_ATTR_PREAMBLE,
	NL80211_PMSR_FTM_REQ_ATTR_NUM_BURSTS_EXP,
	NL80211_PMSR_FTM_REQ_ATTR_BURST_PERIOD,
	NL80211_PMSR_FTM_REQ_ATTR_BURST_DURATION,
	NL80211_PMSR_FTM_REQ_ATTR_FTMS_PER_BURST,
	NL80211_PMSR_FTM_REQ_ATTR_NUM_FTMR_RETRIES,
	NL80211_PMSR_FTM_REQ_ATTR_REQUEST_LCI,
	NL80211_PMSR_FTM_REQ_ATTR_REQUEST_CIVICLOC,
	NL80211_PMSR_FTM_REQ_ATTR_TRIGGER_BASED,
	NL80211_PMSR_FTM_REQ_ATTR_NON_TRIGGER_BASED,
	NL80211_PMSR_FTM_REQ_ATTR_LMR_FEEDBACK,
	NL80211_PMSR_FTM_REQ_ATTR_BSS_COLOR,
	NL80211_PMSR_FTM_REQ_ATTR_RSTA,
	NUM_NL80211_PMSR_FTM_REQ_ATTR,
	NL80211_PMSR_FTM_REQ_ATTR_MAX = NUM_NL80211_PMSR_FTM_REQ_ATTR - 1
};
enum nl80211_peer_measurement_ftm_failure_reasons {
	NL80211_PMSR_FTM_FAILURE_UNSPECIFIED,
	NL80211_PMSR_FTM_FAILURE_NO_RESPONSE,
	NL80211_PMSR_FTM_FAILURE_REJECTED,
	NL80211_PMSR_FTM_FAILURE_WRONG_CHANNEL,
	NL80211_PMSR_FTM_FAILURE_PEER_NOT_CAPABLE,
	NL80211_PMSR_FTM_FAILURE_INVALID_TIMESTAMP,
	NL80211_PMSR_FTM_FAILURE_PEER_BUSY,
	NL80211_PMSR_FTM_FAILURE_BAD_CHANGED_PARAMS,
};
enum nl80211_peer_measurement_ftm_resp {
	__NL80211_PMSR_FTM_RESP_ATTR_INVALID,
	NL80211_PMSR_FTM_RESP_ATTR_FAIL_REASON,
	NL80211_PMSR_FTM_RESP_ATTR_BURST_INDEX,
	NL80211_PMSR_FTM_RESP_ATTR_NUM_FTMR_ATTEMPTS,
	NL80211_PMSR_FTM_RESP_ATTR_NUM_FTMR_SUCCESSES,
	NL80211_PMSR_FTM_RESP_ATTR_BUSY_RETRY_TIME,
	NL80211_PMSR_FTM_RESP_ATTR_NUM_BURSTS_EXP,
	NL80211_PMSR_FTM_RESP_ATTR_BURST_DURATION,
	NL80211_PMSR_FTM_RESP_ATTR_FTMS_PER_BURST,
	NL80211_PMSR_FTM_RESP_ATTR_RSSI_AVG,
	NL80211_PMSR_FTM_RESP_ATTR_RSSI_SPREAD,
	NL80211_PMSR_FTM_RESP_ATTR_TX_RATE,
	NL80211_PMSR_FTM_RESP_ATTR_RX_RATE,
	NL80211_PMSR_FTM_RESP_ATTR_RTT_AVG,
	NL80211_PMSR_FTM_RESP_ATTR_RTT_VARIANCE,
	NL80211_PMSR_FTM_RESP_ATTR_RTT_SPREAD,
	NL80211_PMSR_FTM_RESP_ATTR_DIST_AVG,
	NL80211_PMSR_FTM_RESP_ATTR_DIST_VARIANCE,
	NL80211_PMSR_FTM_RESP_ATTR_DIST_SPREAD,
	NL80211_PMSR_FTM_RESP_ATTR_LCI,
	NL80211_PMSR_FTM_RESP_ATTR_CIVICLOC,
	NL80211_PMSR_FTM_RESP_ATTR_PAD,
	NL80211_PMSR_FTM_RESP_ATTR_BURST_PERIOD,
	NUM_NL80211_PMSR_FTM_RESP_ATTR,
	NL80211_PMSR_FTM_RESP_ATTR_MAX = NUM_NL80211_PMSR_FTM_RESP_ATTR - 1
};
enum nl80211_obss_pd_attributes {
	__NL80211_HE_OBSS_PD_ATTR_INVALID,
	NL80211_HE_OBSS_PD_ATTR_MIN_OFFSET,
	NL80211_HE_OBSS_PD_ATTR_MAX_OFFSET,
	NL80211_HE_OBSS_PD_ATTR_NON_SRG_MAX_OFFSET,
	NL80211_HE_OBSS_PD_ATTR_BSS_COLOR_BITMAP,
	NL80211_HE_OBSS_PD_ATTR_PARTIAL_BSSID_BITMAP,
	NL80211_HE_OBSS_PD_ATTR_SR_CTRL,
	__NL80211_HE_OBSS_PD_ATTR_LAST,
	NL80211_HE_OBSS_PD_ATTR_MAX = __NL80211_HE_OBSS_PD_ATTR_LAST - 1,
};
enum nl80211_bss_color_attributes {
	__NL80211_HE_BSS_COLOR_ATTR_INVALID,
	NL80211_HE_BSS_COLOR_ATTR_COLOR,
	NL80211_HE_BSS_COLOR_ATTR_DISABLED,
	NL80211_HE_BSS_COLOR_ATTR_PARTIAL,
	__NL80211_HE_BSS_COLOR_ATTR_LAST,
	NL80211_HE_BSS_COLOR_ATTR_MAX = __NL80211_HE_BSS_COLOR_ATTR_LAST - 1,
};
enum nl80211_iftype_akm_attributes {
	__NL80211_IFTYPE_AKM_ATTR_INVALID,
	NL80211_IFTYPE_AKM_ATTR_IFTYPES,
	NL80211_IFTYPE_AKM_ATTR_SUITES,
	__NL80211_IFTYPE_AKM_ATTR_LAST,
	NL80211_IFTYPE_AKM_ATTR_MAX = __NL80211_IFTYPE_AKM_ATTR_LAST - 1,
};
enum nl80211_fils_discovery_attributes {
	__NL80211_FILS_DISCOVERY_ATTR_INVALID,
	NL80211_FILS_DISCOVERY_ATTR_INT_MIN,
	NL80211_FILS_DISCOVERY_ATTR_INT_MAX,
	NL80211_FILS_DISCOVERY_ATTR_TMPL,
	__NL80211_FILS_DISCOVERY_ATTR_LAST,
	NL80211_FILS_DISCOVERY_ATTR_MAX = __NL80211_FILS_DISCOVERY_ATTR_LAST - 1
};
#define NL80211_FILS_DISCOVERY_TMPL_MIN_LEN 42
enum nl80211_unsol_bcast_probe_resp_attributes {
	__NL80211_UNSOL_BCAST_PROBE_RESP_ATTR_INVALID,
	NL80211_UNSOL_BCAST_PROBE_RESP_ATTR_INT,
	NL80211_UNSOL_BCAST_PROBE_RESP_ATTR_TMPL,
	__NL80211_UNSOL_BCAST_PROBE_RESP_ATTR_LAST,
	NL80211_UNSOL_BCAST_PROBE_RESP_ATTR_MAX =
		__NL80211_UNSOL_BCAST_PROBE_RESP_ATTR_LAST - 1
};
enum nl80211_sae_pwe_mechanism {
	NL80211_SAE_PWE_UNSPECIFIED,
	NL80211_SAE_PWE_HUNT_AND_PECK,
	NL80211_SAE_PWE_HASH_TO_ELEMENT,
	NL80211_SAE_PWE_BOTH,
};
enum nl80211_sar_type {
	NL80211_SAR_TYPE_POWER,
	NUM_NL80211_SAR_TYPE,
};
enum nl80211_sar_attrs {
	__NL80211_SAR_ATTR_INVALID,
	NL80211_SAR_ATTR_TYPE,
	NL80211_SAR_ATTR_SPECS,
	__NL80211_SAR_ATTR_LAST,
	NL80211_SAR_ATTR_MAX = __NL80211_SAR_ATTR_LAST - 1,
};
enum nl80211_sar_specs_attrs {
	__NL80211_SAR_ATTR_SPECS_INVALID,
	NL80211_SAR_ATTR_SPECS_POWER,
	NL80211_SAR_ATTR_SPECS_RANGE_INDEX,
	NL80211_SAR_ATTR_SPECS_START_FREQ,
	NL80211_SAR_ATTR_SPECS_END_FREQ,
	__NL80211_SAR_ATTR_SPECS_LAST,
	NL80211_SAR_ATTR_SPECS_MAX = __NL80211_SAR_ATTR_SPECS_LAST - 1,
};
enum nl80211_mbssid_config_attributes {
	__NL80211_MBSSID_CONFIG_ATTR_INVALID,
	NL80211_MBSSID_CONFIG_ATTR_MAX_INTERFACES,
	NL80211_MBSSID_CONFIG_ATTR_MAX_EMA_PROFILE_PERIODICITY,
	NL80211_MBSSID_CONFIG_ATTR_INDEX,
	NL80211_MBSSID_CONFIG_ATTR_TX_IFINDEX,
	NL80211_MBSSID_CONFIG_ATTR_EMA,
	NL80211_MBSSID_CONFIG_ATTR_TX_LINK_ID,
	__NL80211_MBSSID_CONFIG_ATTR_LAST,
	NL80211_MBSSID_CONFIG_ATTR_MAX = __NL80211_MBSSID_CONFIG_ATTR_LAST - 1,
};
enum nl80211_ap_settings_flags {
	NL80211_AP_SETTINGS_EXTERNAL_AUTH_SUPPORT	= 1 << 0,
	NL80211_AP_SETTINGS_SA_QUERY_OFFLOAD_SUPPORT	= 1 << 1,
};
enum nl80211_wiphy_radio_attrs {
	__NL80211_WIPHY_RADIO_ATTR_INVALID,
	NL80211_WIPHY_RADIO_ATTR_INDEX,
	NL80211_WIPHY_RADIO_ATTR_FREQ_RANGE,
	NL80211_WIPHY_RADIO_ATTR_INTERFACE_COMBINATION,
	NL80211_WIPHY_RADIO_ATTR_ANTENNA_MASK,
	NL80211_WIPHY_RADIO_ATTR_RTS_THRESHOLD,
	__NL80211_WIPHY_RADIO_ATTR_LAST,
	NL80211_WIPHY_RADIO_ATTR_MAX = __NL80211_WIPHY_RADIO_ATTR_LAST - 1,
};
enum nl80211_wiphy_radio_freq_range {
	__NL80211_WIPHY_RADIO_FREQ_ATTR_INVALID,
	NL80211_WIPHY_RADIO_FREQ_ATTR_START,
	NL80211_WIPHY_RADIO_FREQ_ATTR_END,
	__NL80211_WIPHY_RADIO_FREQ_ATTR_LAST,
	NL80211_WIPHY_RADIO_FREQ_ATTR_MAX = __NL80211_WIPHY_RADIO_FREQ_ATTR_LAST - 1,
};
enum nl80211_s1g_short_beacon_attrs {
	__NL80211_S1G_SHORT_BEACON_ATTR_INVALID,
	NL80211_S1G_SHORT_BEACON_ATTR_HEAD,
	NL80211_S1G_SHORT_BEACON_ATTR_TAIL,
	__NL80211_S1G_SHORT_BEACON_ATTR_LAST,
	NL80211_S1G_SHORT_BEACON_ATTR_MAX =
		__NL80211_S1G_SHORT_BEACON_ATTR_LAST - 1
};
enum nl80211_nan_capabilities {
	__NL80211_NAN_CAPABILITIES_INVALID,
	NL80211_NAN_CAPA_CONFIGURABLE_SYNC,
	NL80211_NAN_CAPA_USERSPACE_DE,
	NL80211_NAN_CAPA_OP_MODE,
	NL80211_NAN_CAPA_NUM_ANTENNAS,
	NL80211_NAN_CAPA_MAX_CHANNEL_SWITCH_TIME,
	NL80211_NAN_CAPA_CAPABILITIES,
	__NL80211_NAN_CAPABILITIES_LAST,
	NL80211_NAN_CAPABILITIES_MAX = __NL80211_NAN_CAPABILITIES_LAST - 1,
};
#define NL80211_NAN_SCHED_NOT_AVAIL_SLOT 0xff
#endif
/* ==== END nl80211.h ==== */

/* ---- linux/ieee80211.h (and -ht, -vht, -he, -eht): frames ---- */
#define FCS_LEN 4
#define IEEE80211_FCTL_VERS 0x0003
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
#define IEEE80211_FCTL_CTL_EXT 0x0f00
#define IEEE80211_SCTL_FRAG 0x000F
#define IEEE80211_SCTL_SEQ 0xFFF0
#define IEEE80211_FTYPE_MGMT 0x0000
#define IEEE80211_FTYPE_CTL 0x0004
#define IEEE80211_FTYPE_DATA 0x0008
#define IEEE80211_FTYPE_EXT 0x000c
#define IEEE80211_STYPE_ASSOC_REQ 0x0000
#define IEEE80211_STYPE_ASSOC_RESP 0x0010
#define IEEE80211_STYPE_REASSOC_REQ 0x0020
#define IEEE80211_STYPE_REASSOC_RESP 0x0030
#define IEEE80211_STYPE_PROBE_REQ 0x0040
#define IEEE80211_STYPE_PROBE_RESP 0x0050
#define IEEE80211_STYPE_BEACON 0x0080
#define IEEE80211_STYPE_ATIM 0x0090
#define IEEE80211_STYPE_DISASSOC 0x00A0
#define IEEE80211_STYPE_AUTH 0x00B0
#define IEEE80211_STYPE_DEAUTH 0x00C0
#define IEEE80211_STYPE_ACTION 0x00D0
#define IEEE80211_STYPE_TRIGGER 0x0020
#define IEEE80211_STYPE_CTL_EXT 0x0060
#define IEEE80211_STYPE_BACK_REQ 0x0080
#define IEEE80211_STYPE_BACK 0x0090
#define IEEE80211_STYPE_PSPOLL 0x00A0
#define IEEE80211_STYPE_RTS 0x00B0
#define IEEE80211_STYPE_CTS 0x00C0
#define IEEE80211_STYPE_ACK 0x00D0
#define IEEE80211_STYPE_CFEND 0x00E0
#define IEEE80211_STYPE_CFENDACK 0x00F0
#define IEEE80211_STYPE_DATA 0x0000
#define IEEE80211_STYPE_DATA_CFACK 0x0010
#define IEEE80211_STYPE_DATA_CFPOLL 0x0020
#define IEEE80211_STYPE_DATA_CFACKPOLL 0x0030
#define IEEE80211_STYPE_NULLFUNC 0x0040
#define IEEE80211_STYPE_CFACK 0x0050
#define IEEE80211_STYPE_CFPOLL 0x0060
#define IEEE80211_STYPE_CFACKPOLL 0x0070
#define IEEE80211_STYPE_QOS_DATA 0x0080
#define IEEE80211_STYPE_QOS_DATA_CFACK 0x0090
#define IEEE80211_STYPE_QOS_DATA_CFPOLL 0x00A0
#define IEEE80211_STYPE_QOS_DATA_CFACKPOLL 0x00B0
#define IEEE80211_STYPE_QOS_NULLFUNC 0x00C0
#define IEEE80211_STYPE_QOS_CFACK 0x00D0
#define IEEE80211_STYPE_QOS_CFPOLL 0x00E0
#define IEEE80211_STYPE_QOS_CFACKPOLL 0x00F0
#define IEEE80211_STYPE_S1G_BEACON 0x0010
#define IEEE80211_SEQ_TO_SN(seq) (((seq) & IEEE80211_SCTL_SEQ) >> 4)
#define IEEE80211_SN_TO_SEQ(ssn) (((ssn) << 4) & IEEE80211_SCTL_SEQ)
#define IEEE80211_SN_MASK ((IEEE80211_SCTL_SEQ) >> 4)
#define IEEE80211_MAX_SN IEEE80211_SN_MASK
#define IEEE80211_SN_MODULO (IEEE80211_MAX_SN + 1)
static inline bool ieee80211_sn_less(u16 a, u16 b) { return ((a - b) & IEEE80211_SN_MASK) > (IEEE80211_SN_MODULO >> 1); }
static inline u16 ieee80211_sn_add(u16 a, u16 b) { return (a + b) & IEEE80211_SN_MASK; }
static inline u16 ieee80211_sn_inc(u16 sn) { return ieee80211_sn_add(sn, 1); }
static inline u16 ieee80211_sn_sub(u16 a, u16 b) { return (a - b) & IEEE80211_SN_MASK; }
#define IEEE80211_QOS_CTL_LEN 2
#define IEEE80211_QOS_CTL_TAG1D_MASK 0x0007
#define IEEE80211_QOS_CTL_TID_MASK 0x000f
#define IEEE80211_QOS_CTL_EOSP 0x0010
#define IEEE80211_QOS_CTL_ACK_POLICY_NORMAL 0x0000
#define IEEE80211_QOS_CTL_ACK_POLICY_NOACK 0x0020
#define IEEE80211_QOS_CTL_ACK_POLICY_NO_EXPL 0x0040
#define IEEE80211_QOS_CTL_ACK_POLICY_BLOCKACK 0x0060
#define IEEE80211_QOS_CTL_ACK_POLICY_MASK 0x0060
#define IEEE80211_QOS_CTL_A_MSDU_PRESENT 0x0080
#define IEEE80211_QOS_CTL_MESH_CONTROL_PRESENT 0x0100
#define IEEE80211_HT_CTL_LEN 4
#define IEEE80211_MAX_SSID_LEN 32
#define IEEE80211_MAX_DATA_LEN 2304
#define IEEE80211_MAX_FRAME_LEN 2352
#define IEEE80211_MAX_MPDU_LEN_HT_3839 3839
#define IEEE80211_MAX_MPDU_LEN_HT_7935 7935
#define IEEE80211_MAX_MPDU_LEN_VHT_3895 3895
#define IEEE80211_MAX_MPDU_LEN_VHT_7991 7991
#define IEEE80211_MAX_MPDU_LEN_VHT_11454 11454
#define IEEE80211_MIN_AMPDU_BUF 0x8
#define IEEE80211_MAX_AMPDU_BUF_HT 0x40
#define IEEE80211_MAX_AMPDU_BUF_HE 0x100
#define IEEE80211_MAX_AMPDU_BUF_EHT 0x400
#define IEEE80211_MAX_AMPDU_BUF IEEE80211_MAX_AMPDU_BUF_EHT
#define IEEE80211_NUM_TIDS 16
#define IEEE80211_FIRST_TSPEC_TSID 8
#define IEEE80211_MAX_CHAINS 4
#define IEEE80211_MLD_MAX_NUM_LINKS 15
#define IEEE80211_CCMP_HDR_LEN 8
#define IEEE80211_CCMP_MIC_LEN 8
#define IEEE80211_CCMP_PN_LEN 6
#define IEEE80211_CCMP_256_HDR_LEN 8
#define IEEE80211_CCMP_256_MIC_LEN 16
#define IEEE80211_GCMP_HDR_LEN 8
#define IEEE80211_GCMP_MIC_LEN 16
#define IEEE80211_GCMP_PN_LEN 6
#define IEEE80211_TKIP_IV_LEN 8
#define IEEE80211_TKIP_ICV_LEN 4
#define IEEE80211_WEP_IV_LEN 4
#define IEEE80211_WEP_ICV_LEN 4
#define IEEE80211_CMAC_PN_LEN 6
#define IEEE80211_GMAC_PN_LEN 6
#define IEEE80211_MAX_PN_LEN 16
#define IEEE80211_TU_TO_EXP_TIME(x) (jiffies + usecs_to_jiffies((x) * 1024))
#define TU_TO_EXP_TIME(x) IEEE80211_TU_TO_EXP_TIME(x)
#define TU_TO_JIFFIES(x) (usecs_to_jiffies((x) * 1024))

struct ieee80211_hdr { __le16 frame_control, duration_id; u8 addr1[ETH_ALEN], addr2[ETH_ALEN], addr3[ETH_ALEN];
                       __le16 seq_ctrl; u8 addr4[ETH_ALEN]; } __packed __aligned(2);
struct ieee80211_hdr_3addr { __le16 frame_control, duration_id; u8 addr1[ETH_ALEN], addr2[ETH_ALEN], addr3[ETH_ALEN];
                             __le16 seq_ctrl; } __packed __aligned(2);
struct ieee80211_qos_hdr { __le16 frame_control, duration_id; u8 addr1[ETH_ALEN], addr2[ETH_ALEN], addr3[ETH_ALEN];
                           __le16 seq_ctrl, qos_ctrl; } __packed __aligned(2);
struct ieee80211_rts { __le16 frame_control, duration; u8 ra[ETH_ALEN], ta[ETH_ALEN]; } __packed __aligned(2);
struct ieee80211_cts { __le16 frame_control, duration; u8 ra[ETH_ALEN]; } __packed __aligned(2);
struct ieee80211_pspoll { __le16 frame_control, aid; u8 bssid[ETH_ALEN], ta[ETH_ALEN]; } __packed __aligned(2);
struct ieee80211_bar { __le16 frame_control, duration; u8 ra[ETH_ALEN], ta[ETH_ALEN]; __le16 control, start_seq_num; } __packed;
#define IEEE80211_BAR_CTRL_ACK_POLICY_NORMAL 0x0000
#define IEEE80211_BAR_CTRL_MULTI_TID 0x0002
#define IEEE80211_BAR_CTRL_CBMTID_COMPRESSED_BA 0x0004
#define IEEE80211_BAR_CTRL_TID_INFO_MASK 0xf000
#define IEEE80211_BAR_CTRL_TID_INFO_SHIFT 12
#define WLAN_CATEGORY_SPECTRUM_MGMT 0
#define WLAN_CATEGORY_QOS 1
#define WLAN_CATEGORY_DLS 2
#define WLAN_CATEGORY_BACK 3
#define WLAN_CATEGORY_PUBLIC 4
#define WLAN_CATEGORY_HT 7
#define WLAN_CATEGORY_SA_QUERY 8
#define WLAN_CATEGORY_VHT 21
#define WLAN_CATEGORY_S1G 22
#define WLAN_CATEGORY_PROTECTED_EHT 37
#define WLAN_ACTION_ADDBA_REQ 0
#define WLAN_ACTION_ADDBA_RESP 1
#define WLAN_ACTION_DELBA 2
#define IEEE80211_ADDBA_PARAM_AMSDU_MASK 0x0001
#define IEEE80211_ADDBA_PARAM_POLICY_MASK 0x0002
#define IEEE80211_ADDBA_PARAM_TID_MASK 0x003C
#define IEEE80211_ADDBA_PARAM_BUF_SIZE_MASK 0xFFC0
#define IEEE80211_DELBA_PARAM_TID_MASK 0xF000
#define IEEE80211_DELBA_PARAM_INITIATOR_MASK 0x0800
struct ieee80211_mgmt {
    __le16 frame_control, duration;
    u8 da[ETH_ALEN], sa[ETH_ALEN], bssid[ETH_ALEN];
    __le16 seq_ctrl;
    union {
        struct { __le16 auth_alg, auth_transaction, status_code; u8 variable[0]; } __packed auth;
        struct { __le16 reason_code; } __packed deauth;
        struct { __le16 capab_info, listen_interval; u8 variable[0]; } __packed assoc_req;
        struct { __le16 capab_info, status_code, aid; u8 variable[0]; } __packed assoc_resp, reassoc_resp;
        struct { __le16 capab_info, listen_interval; u8 current_ap[ETH_ALEN]; u8 variable[0]; } __packed reassoc_req;
        struct { __le16 reason_code; } __packed disassoc;
        struct { __le64 timestamp; __le16 beacon_int, capab_info; u8 variable[0]; } __packed beacon;
        struct { u8 variable[0]; } __packed probe_req;
        struct { __le64 timestamp; __le16 beacon_int, capab_info; u8 variable[0]; } __packed probe_resp;
        struct {
            u8 category;
            u8 action_code;
            union {
                struct { u8 dialog_token; __le16 capab, timeout, start_seq_num; u8 variable[0]; } __packed addba_req;
                struct { u8 dialog_token; __le16 status, capab, timeout; u8 variable[0]; } __packed addba_resp;
                struct { __le16 params, reason_code; } __packed delba;
                u8 variable[0];
            };
        } __packed action;
    } u;
} __packed __aligned(2);
#define IEEE80211_MIN_ACTION_SIZE(type) offsetofend(struct ieee80211_mgmt, u.action.type)
static inline bool ieee80211_has_tods(__le16 fc) { return (fc & cpu_to_le16(IEEE80211_FCTL_TODS)) != 0; }
static inline bool ieee80211_has_fromds(__le16 fc) { return (fc & cpu_to_le16(IEEE80211_FCTL_FROMDS)) != 0; }
static inline bool ieee80211_has_a4(__le16 fc)
{
    __le16 t = cpu_to_le16(IEEE80211_FCTL_TODS | IEEE80211_FCTL_FROMDS);
    return (fc & t) == t;
}
static inline bool ieee80211_has_morefrags(__le16 fc) { return (fc & cpu_to_le16(IEEE80211_FCTL_MOREFRAGS)) != 0; }
static inline bool ieee80211_has_retry(__le16 fc) { return (fc & cpu_to_le16(IEEE80211_FCTL_RETRY)) != 0; }
static inline bool ieee80211_has_pm(__le16 fc) { return (fc & cpu_to_le16(IEEE80211_FCTL_PM)) != 0; }
static inline bool ieee80211_has_moredata(__le16 fc) { return (fc & cpu_to_le16(IEEE80211_FCTL_MOREDATA)) != 0; }
static inline bool ieee80211_has_protected(__le16 fc) { return (fc & cpu_to_le16(IEEE80211_FCTL_PROTECTED)) != 0; }
static inline bool ieee80211_has_order(__le16 fc) { return (fc & cpu_to_le16(IEEE80211_FCTL_ORDER)) != 0; }
#define MT76K_FC(name, mask, val) static inline bool ieee80211_is_##name(__le16 fc) { return (fc & cpu_to_le16(mask)) == cpu_to_le16(val); }
MT76K_FC(mgmt, IEEE80211_FCTL_FTYPE, IEEE80211_FTYPE_MGMT)
MT76K_FC(ctl, IEEE80211_FCTL_FTYPE, IEEE80211_FTYPE_CTL)
MT76K_FC(data, IEEE80211_FCTL_FTYPE, IEEE80211_FTYPE_DATA)
MT76K_FC(ext, IEEE80211_FCTL_FTYPE, IEEE80211_FTYPE_EXT)
MT76K_FC(data_qos, IEEE80211_FCTL_FTYPE | IEEE80211_STYPE_QOS_DATA, IEEE80211_FTYPE_DATA | IEEE80211_STYPE_QOS_DATA)
MT76K_FC(data_present, IEEE80211_FCTL_FTYPE | 0x40, IEEE80211_FTYPE_DATA)
MT76K_FC(assoc_req, IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE, IEEE80211_FTYPE_MGMT | IEEE80211_STYPE_ASSOC_REQ)
MT76K_FC(assoc_resp, IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE, IEEE80211_FTYPE_MGMT | IEEE80211_STYPE_ASSOC_RESP)
MT76K_FC(reassoc_req, IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE, IEEE80211_FTYPE_MGMT | IEEE80211_STYPE_REASSOC_REQ)
MT76K_FC(reassoc_resp, IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE, IEEE80211_FTYPE_MGMT | IEEE80211_STYPE_REASSOC_RESP)
MT76K_FC(probe_req, IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE, IEEE80211_FTYPE_MGMT | IEEE80211_STYPE_PROBE_REQ)
MT76K_FC(probe_resp, IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE, IEEE80211_FTYPE_MGMT | IEEE80211_STYPE_PROBE_RESP)
MT76K_FC(beacon, IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE, IEEE80211_FTYPE_MGMT | IEEE80211_STYPE_BEACON)
MT76K_FC(atim, IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE, IEEE80211_FTYPE_MGMT | IEEE80211_STYPE_ATIM)
MT76K_FC(disassoc, IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE, IEEE80211_FTYPE_MGMT | IEEE80211_STYPE_DISASSOC)
MT76K_FC(auth, IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE, IEEE80211_FTYPE_MGMT | IEEE80211_STYPE_AUTH)
MT76K_FC(deauth, IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE, IEEE80211_FTYPE_MGMT | IEEE80211_STYPE_DEAUTH)
MT76K_FC(action, IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE, IEEE80211_FTYPE_MGMT | IEEE80211_STYPE_ACTION)
MT76K_FC(back_req, IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE, IEEE80211_FTYPE_CTL | IEEE80211_STYPE_BACK_REQ)
MT76K_FC(back, IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE, IEEE80211_FTYPE_CTL | IEEE80211_STYPE_BACK)
MT76K_FC(pspoll, IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE, IEEE80211_FTYPE_CTL | IEEE80211_STYPE_PSPOLL)
MT76K_FC(rts, IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE, IEEE80211_FTYPE_CTL | IEEE80211_STYPE_RTS)
MT76K_FC(cts, IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE, IEEE80211_FTYPE_CTL | IEEE80211_STYPE_CTS)
MT76K_FC(ack, IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE, IEEE80211_FTYPE_CTL | IEEE80211_STYPE_ACK)
MT76K_FC(trigger, IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE, IEEE80211_FTYPE_CTL | IEEE80211_STYPE_TRIGGER)
MT76K_FC(nullfunc, IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE, IEEE80211_FTYPE_DATA | IEEE80211_STYPE_NULLFUNC)
MT76K_FC(qos_nullfunc, IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE, IEEE80211_FTYPE_DATA | IEEE80211_STYPE_QOS_NULLFUNC)
MT76K_FC(s1g_beacon, IEEE80211_FCTL_FTYPE | IEEE80211_FCTL_STYPE, IEEE80211_FTYPE_EXT | IEEE80211_STYPE_S1G_BEACON)
static inline bool ieee80211_is_any_nullfunc(__le16 fc) { return ieee80211_is_nullfunc(fc) || ieee80211_is_qos_nullfunc(fc); }
static inline bool ieee80211_is_bufferable_mmpdu(struct sk_buff* skb);
static inline bool ieee80211_is_first_frag(__le16 seq_ctrl) { return !(seq_ctrl & cpu_to_le16(IEEE80211_SCTL_FRAG)); }
static inline bool ieee80211_is_frag(struct ieee80211_hdr* h)
{
    return ieee80211_has_morefrags(h->frame_control) || (h->seq_ctrl & cpu_to_le16(IEEE80211_SCTL_FRAG));
}
static inline u8* ieee80211_get_qos_ctl(struct ieee80211_hdr* h)
{
    u8* p = (u8*)h;
    return ieee80211_has_a4(h->frame_control) ? p + 30 : p + 24;
}
static inline u8 ieee80211_get_tid(struct ieee80211_hdr* h) { return ieee80211_get_qos_ctl(h)[0] & IEEE80211_QOS_CTL_TID_MASK; }
static inline u8* ieee80211_get_SA(struct ieee80211_hdr* h)
{
    if (ieee80211_has_a4(h->frame_control))
        return h->addr4;
    if (ieee80211_has_fromds(h->frame_control))
        return h->addr3;
    return h->addr2;
}
static inline u8* ieee80211_get_DA(struct ieee80211_hdr* h)
{
    return ieee80211_has_tods(h->frame_control) ? h->addr3 : h->addr1;
}
static inline unsigned int ieee80211_hdrlen(__le16 fc)
{
    unsigned hdrlen = 24;
    if (ieee80211_is_ext(fc))
        return 10;
    if (ieee80211_is_data(fc)) {
        if (ieee80211_has_a4(fc))
            hdrlen = 30;
        if (ieee80211_is_data_qos(fc)) {
            hdrlen += IEEE80211_QOS_CTL_LEN;
            if (ieee80211_has_order(fc))
                hdrlen += IEEE80211_HT_CTL_LEN;
        }
        return hdrlen;
    }
    if (ieee80211_is_mgmt(fc)) {
        if (ieee80211_has_order(fc))
            hdrlen += IEEE80211_HT_CTL_LEN;
        return hdrlen;
    }
    if (ieee80211_is_ctl(fc)) {
        if ((fc & cpu_to_le16(0x00E0)) == cpu_to_le16(0x00C0))
            return 10;
        return 16;
    }
    return hdrlen;
}
static inline unsigned int ieee80211_get_hdrlen_from_skb(const struct sk_buff* skb)
{
    unsigned n;
    if (skb->len < 10)
        return 0;
    n = ieee80211_hdrlen(((const struct ieee80211_hdr*)skb->data)->frame_control);
    return n > skb->len ? 0 : n;
}
static inline bool ieee80211_is_robust_mgmt_frame(struct sk_buff* skb)
{
    struct ieee80211_mgmt* m = (struct ieee80211_mgmt*)skb->data;
    if (skb->len < 24 || !ieee80211_is_mgmt(m->frame_control))
        return false;
    if (ieee80211_is_disassoc(m->frame_control) || ieee80211_is_deauth(m->frame_control))
        return true;
    if (ieee80211_is_action(m->frame_control)) {
        u8 c = m->u.action.category;
        if (ieee80211_has_protected(m->frame_control))
            return true;
        return c != WLAN_CATEGORY_PUBLIC && c != WLAN_CATEGORY_HT && c != 127 && c != 126 && c != WLAN_CATEGORY_SPECTRUM_MGMT
               && c != 6 && c != 9;
    }
    return false;
}
static inline bool ieee80211_is_bufferable_mmpdu(struct sk_buff* skb)
{
    struct ieee80211_mgmt* m = (struct ieee80211_mgmt*)skb->data;
    __le16 fc = m->frame_control;
    if (!ieee80211_is_mgmt(fc))
        return false;
    if (ieee80211_is_disassoc(fc) || ieee80211_is_deauth(fc))
        return true;
    if (!ieee80211_is_action(fc))
        return false;
    return m->u.action.category != WLAN_CATEGORY_PUBLIC;
}

/* capability field, status and reason codes */
#define WLAN_CAPABILITY_ESS (1 << 0)
#define WLAN_CAPABILITY_IBSS (1 << 1)
#define WLAN_CAPABILITY_PRIVACY (1 << 4)
#define WLAN_CAPABILITY_SHORT_PREAMBLE (1 << 5)
#define WLAN_CAPABILITY_SPECTRUM_MGMT (1 << 8)
#define WLAN_CAPABILITY_QOS (1 << 9)
#define WLAN_CAPABILITY_SHORT_SLOT_TIME (1 << 10)
#define WLAN_STATUS_SUCCESS 0
#define WLAN_REASON_UNSPECIFIED 1
#define WLAN_REASON_DEAUTH_LEAVING 3
#define WLAN_AUTH_OPEN 0
/* elements */
#define WLAN_EID_SSID 0
#define WLAN_EID_SUPP_RATES 1
#define WLAN_EID_DS_PARAMS 3
#define WLAN_EID_TIM 5
#define WLAN_EID_COUNTRY 7
#define WLAN_EID_PWR_CONSTRAINT 32
#define WLAN_EID_CHANNEL_SWITCH 37
#define WLAN_EID_ERP_INFO 42
#define WLAN_EID_HT_CAPABILITY 45
#define WLAN_EID_RSN 48
#define WLAN_EID_EXT_SUPP_RATES 50
#define WLAN_EID_HT_OPERATION 61
#define WLAN_EID_SECONDARY_CHANNEL_OFFSET 62
#define WLAN_EID_MULTIPLE_BSSID 71
#define WLAN_EID_EXT_CAPABILITY 127
#define WLAN_EID_VHT_CAPABILITY 191
#define WLAN_EID_VHT_OPERATION 192
#define WLAN_EID_WIDE_BW_CHANNEL_SWITCH 194
#define WLAN_EID_CHANNEL_SWITCH_WRAPPER 196
#define WLAN_EID_VENDOR_SPECIFIC 221
#define WLAN_EID_EXTENSION 255
#define WLAN_EID_EXT_HE_CAPABILITY 35
#define WLAN_EID_EXT_HE_OPERATION 36
#define WLAN_EID_EXT_HE_MU_EDCA 38
#define WLAN_EID_EXT_HE_6GHZ_CAPA 59
#define WLAN_EID_EXT_EHT_OPERATION 106
#define WLAN_EID_EXT_EHT_MULTI_LINK 107
#define WLAN_EID_EXT_EHT_CAPABILITY 108
#define WLAN_EID_EXT_TID_TO_LINK_MAPPING 109
#define WLAN_EXT_CAPA1_EXT_CHANNEL_SWITCHING BIT(2)
#define WLAN_EXT_CAPA3_MULTI_BSSID_SUPPORT BIT(6)
#define WLAN_EXT_CAPA8_OPMODE_NOTIF BIT(6)
#define WLAN_EXT_CAPA10_TWT_RESPONDER_SUPPORT BIT(6)
#define WLAN_OUI_MICROSOFT 0x0050f2
#define WLAN_OUI_TYPE_MICROSOFT_WMM 2
struct element { u8 id, datalen; u8 data[0]; } __packed;
extern const unsigned char rfc1042_header[6];   /* mt76_glue.c */
extern const unsigned char bridge_tunnel_header[6];
#define for_each_element(_elem, _data, _datalen)                                                                    \
    for (_elem = (const struct element*)(_data);                                                                    \
         (const u8*)(_data) + (_datalen) - (const u8*)_elem >= (int)sizeof(*_elem) &&                                \
         (const u8*)(_data) + (_datalen) - (const u8*)_elem >= (int)sizeof(*_elem) + _elem->datalen;                 \
         _elem = (const struct element*)(_elem->data + _elem->datalen))
#define for_each_element_id(e, id, d, n) for_each_element(e, d, n) if (e->id == (id))
static inline const struct element* cfg80211_find_elem(u8 eid, const u8* ies, unsigned len)
{
    const struct element* e;
    for_each_element(e, ies, len)
        if (e->id == eid)
            return e;
    return 0;
}
static inline const struct element* cfg80211_find_ext_elem(u8 ext, const u8* ies, unsigned len)
{
    const struct element* e;
    for_each_element(e, ies, len)
        if (e->id == WLAN_EID_EXTENSION && e->datalen && e->data[0] == ext)
            return e;
    return 0;
}
#define cfg80211_find_ie(eid, ies, len) ((const u8*)cfg80211_find_elem(eid, ies, len))
#define cfg80211_find_ext_ie(ext, ies, len) ((const u8*)cfg80211_find_ext_elem(ext, ies, len))
static inline const u8* cfg80211_find_vendor_ie(unsigned oui, int oui_type, const u8* ies, unsigned len)
{
    const struct element* e;
    for_each_element(e, ies, len)
        if (e->id == WLAN_EID_VENDOR_SPECIFIC && e->datalen >= 4 &&
            (unsigned)(e->data[0] << 16 | e->data[1] << 8 | e->data[2]) == oui && (oui_type < 0 || e->data[3] == oui_type))
            return (const u8*)e;
    return 0;
}
struct ieee80211_tim_ie { u8 dtim_count, dtim_period, bitmap_ctrl; u8 virtual_map[1]; } __packed;
struct ieee80211_channel_sw_ie { u8 mode, new_ch_num, count; } __packed;

/* ciphers */
#define SUITE(oui, id) (((oui) << 8) | (id))
#define WLAN_CIPHER_SUITE_USE_GROUP SUITE(0x000FAC, 0)
#define WLAN_CIPHER_SUITE_WEP40 SUITE(0x000FAC, 1)
#define WLAN_CIPHER_SUITE_TKIP SUITE(0x000FAC, 2)
#define WLAN_CIPHER_SUITE_CCMP SUITE(0x000FAC, 4)
#define WLAN_CIPHER_SUITE_WEP104 SUITE(0x000FAC, 5)
#define WLAN_CIPHER_SUITE_AES_CMAC SUITE(0x000FAC, 6)
#define WLAN_CIPHER_SUITE_GCMP SUITE(0x000FAC, 8)
#define WLAN_CIPHER_SUITE_GCMP_256 SUITE(0x000FAC, 9)
#define WLAN_CIPHER_SUITE_CCMP_256 SUITE(0x000FAC, 10)
#define WLAN_CIPHER_SUITE_BIP_GMAC_128 SUITE(0x000FAC, 11)
#define WLAN_CIPHER_SUITE_BIP_GMAC_256 SUITE(0x000FAC, 12)
#define WLAN_CIPHER_SUITE_BIP_CMAC_256 SUITE(0x000FAC, 13)
#define WLAN_CIPHER_SUITE_SMS4 SUITE(0x001472, 1)
#define WLAN_KEY_LEN_WEP40 5
#define WLAN_KEY_LEN_WEP104 13
#define WLAN_KEY_LEN_CCMP 16
#define WLAN_KEY_LEN_TKIP 32
#define WLAN_MAX_KEY_LEN 32
#define NUM_DEFAULT_KEYS 4
#define NUM_DEFAULT_MGMT_KEYS 2
#define NUM_DEFAULT_BEACON_KEYS 2
#define WLAN_GTK_REKEY_KEK_LEN 16
#define WLAN_GTK_REKEY_KCK_LEN 16
#define WLAN_GTK_REKEY_REPLAY_CTR_LEN 8
#define NL80211_KEK_LEN 16
#define NL80211_KCK_LEN 16
#define NL80211_REPLAY_CTR_LEN 8
#define WLAN_PMK_LEN 32

/* HT */
#define IEEE80211_HT_MCS_MASK_LEN 10
struct ieee80211_mcs_info { u8 rx_mask[IEEE80211_HT_MCS_MASK_LEN]; __le16 rx_highest; u8 tx_params; u8 reserved[3]; } __packed;
#define IEEE80211_HT_MCS_RX_HIGHEST_MASK 0x3ff
#define IEEE80211_HT_MCS_TX_DEFINED 0x01
#define IEEE80211_HT_MCS_TX_RX_DIFF 0x02
#define IEEE80211_HT_MCS_TX_MAX_STREAMS_MASK 0x0C
#define IEEE80211_HT_MCS_TX_MAX_STREAMS_SHIFT 2
#define IEEE80211_HT_MCS_TX_MAX_STREAMS 4
#define IEEE80211_HT_MCS_TX_UNEQUAL_MODULATION 0x10
#define IEEE80211_HT_MCS_UNEQUAL_MODULATION_START 33
struct ieee80211_ht_cap { __le16 cap_info; u8 ampdu_params_info; struct ieee80211_mcs_info mcs; __le16 extended_ht_cap_info;
                          __le32 tx_BF_cap_info; u8 antenna_selection_info; } __packed;
#define IEEE80211_HT_CAP_LDPC_CODING 0x0001
#define IEEE80211_HT_CAP_SUP_WIDTH_20_40 0x0002
#define IEEE80211_HT_CAP_SM_PS 0x000C
#define IEEE80211_HT_CAP_SM_PS_SHIFT 2
#define IEEE80211_HT_CAP_GRN_FLD 0x0010
#define IEEE80211_HT_CAP_SGI_20 0x0020
#define IEEE80211_HT_CAP_SGI_40 0x0040
#define IEEE80211_HT_CAP_TX_STBC 0x0080
#define IEEE80211_HT_CAP_RX_STBC 0x0300
#define IEEE80211_HT_CAP_RX_STBC_SHIFT 8
#define IEEE80211_HT_CAP_DELAY_BA 0x0400
#define IEEE80211_HT_CAP_MAX_AMSDU 0x0800
#define IEEE80211_HT_CAP_DSSSCCK40 0x1000
#define IEEE80211_HT_CAP_40MHZ_INTOLERANT 0x4000
#define IEEE80211_HT_CAP_LSIG_TXOP_PROT 0x8000
#define IEEE80211_HT_AMPDU_PARM_FACTOR 0x03
#define IEEE80211_HT_AMPDU_PARM_DENSITY 0x1C
#define IEEE80211_HT_AMPDU_PARM_DENSITY_SHIFT 2
enum ieee80211_max_ampdu_length_exp { IEEE80211_HT_MAX_AMPDU_8K = 0, IEEE80211_HT_MAX_AMPDU_16K = 1,
                                      IEEE80211_HT_MAX_AMPDU_32K = 2, IEEE80211_HT_MAX_AMPDU_64K = 3 };
#define IEEE80211_HT_MAX_AMPDU_FACTOR 13
enum ieee80211_min_mpdu_spacing { IEEE80211_HT_MPDU_DENSITY_NONE = 0, IEEE80211_HT_MPDU_DENSITY_0_25 = 1,
                                  IEEE80211_HT_MPDU_DENSITY_0_5 = 2, IEEE80211_HT_MPDU_DENSITY_1 = 3,
                                  IEEE80211_HT_MPDU_DENSITY_2 = 4, IEEE80211_HT_MPDU_DENSITY_4 = 5,
                                  IEEE80211_HT_MPDU_DENSITY_8 = 6, IEEE80211_HT_MPDU_DENSITY_16 = 7 };
struct ieee80211_ht_operation { u8 primary_chan, ht_param; __le16 operation_mode, stbc_param; u8 basic_set[16]; } __packed;
#define IEEE80211_HT_PARAM_CHA_SEC_OFFSET 0x03
#define IEEE80211_HT_PARAM_CHA_SEC_NONE 0x00
#define IEEE80211_HT_PARAM_CHA_SEC_ABOVE 0x01
#define IEEE80211_HT_PARAM_CHA_SEC_BELOW 0x03
#define IEEE80211_HT_PARAM_CHAN_WIDTH_ANY 0x04
#define IEEE80211_HT_PARAM_RIFS_MODE 0x08
#define IEEE80211_HT_OP_MODE_PROTECTION 0x0003
#define IEEE80211_HT_OP_MODE_PROTECTION_NONE 0
#define IEEE80211_HT_OP_MODE_PROTECTION_NONMEMBER 1
#define IEEE80211_HT_OP_MODE_PROTECTION_20MHZ 2
#define IEEE80211_HT_OP_MODE_PROTECTION_NONHT_MIXED 3
#define IEEE80211_HT_OP_MODE_NON_GF_STA_PRSNT 0x0004
#define IEEE80211_HT_OP_MODE_NON_HT_STA_PRSNT 0x0010
#define IEEE80211_OPMODE_NOTIF_CHANWIDTH_MASK 0x03
#define IEEE80211_OPMODE_NOTIF_RX_NSS_MASK 0x70
#define IEEE80211_OPMODE_NOTIF_RX_NSS_SHIFT 4
#define IEEE80211_WMM_IE_STA_QOSINFO_AC_VO (1 << 0)
#define IEEE80211_WMM_IE_STA_QOSINFO_AC_VI (1 << 1)
#define IEEE80211_WMM_IE_STA_QOSINFO_AC_BK (1 << 2)
#define IEEE80211_WMM_IE_STA_QOSINFO_AC_BE (1 << 3)
#define IEEE80211_WMM_IE_STA_QOSINFO_AC_MASK 0x0f
#define IEEE80211_WMM_IE_STA_QOSINFO_SP_ALL 0x00
#define IEEE80211_WMM_IE_STA_QOSINFO_SP_MASK 0x03
#define IEEE80211_WMM_IE_STA_QOSINFO_SP_SHIFT 5

/* VHT */
struct ieee80211_vht_mcs_info { __le16 rx_mcs_map, rx_highest, tx_mcs_map, tx_highest; } __packed;
struct ieee80211_vht_cap { __le32 vht_cap_info; struct ieee80211_vht_mcs_info supp_mcs; } __packed;
struct ieee80211_vht_operation { u8 chan_width, center_freq_seg0_idx, center_freq_seg1_idx; __le16 basic_mcs_set; } __packed;
#define IEEE80211_VHT_MCS_SUPPORT_0_7 0
#define IEEE80211_VHT_MCS_SUPPORT_0_8 1
#define IEEE80211_VHT_MCS_SUPPORT_0_9 2
#define IEEE80211_VHT_MCS_NOT_SUPPORTED 3
#define IEEE80211_VHT_EXT_NSS_BW_CAPABLE (1 << 13)
#define IEEE80211_VHT_CAP_MAX_MPDU_LENGTH_3895 0x00000000
#define IEEE80211_VHT_CAP_MAX_MPDU_LENGTH_7991 0x00000001
#define IEEE80211_VHT_CAP_MAX_MPDU_LENGTH_11454 0x00000002
#define IEEE80211_VHT_CAP_MAX_MPDU_MASK 0x00000003
#define IEEE80211_VHT_CAP_SUPP_CHAN_WIDTH_160MHZ 0x00000004
#define IEEE80211_VHT_CAP_SUPP_CHAN_WIDTH_160_80PLUS80MHZ 0x00000008
#define IEEE80211_VHT_CAP_SUPP_CHAN_WIDTH_MASK 0x0000000C
#define IEEE80211_VHT_CAP_SUPP_CHAN_WIDTH_SHIFT 2
#define IEEE80211_VHT_CAP_RXLDPC 0x00000010
#define IEEE80211_VHT_CAP_SHORT_GI_80 0x00000020
#define IEEE80211_VHT_CAP_SHORT_GI_160 0x00000040
#define IEEE80211_VHT_CAP_TXSTBC 0x00000080
#define IEEE80211_VHT_CAP_RXSTBC_1 0x00000100
#define IEEE80211_VHT_CAP_RXSTBC_2 0x00000200
#define IEEE80211_VHT_CAP_RXSTBC_MASK 0x00000700
#define IEEE80211_VHT_CAP_RXSTBC_SHIFT 8
#define IEEE80211_VHT_CAP_SU_BEAMFORMER_CAPABLE 0x00000800
#define IEEE80211_VHT_CAP_SU_BEAMFORMEE_CAPABLE 0x00001000
#define IEEE80211_VHT_CAP_BEAMFORMEE_STS_SHIFT 13
#define IEEE80211_VHT_CAP_BEAMFORMEE_STS_MASK (7 << IEEE80211_VHT_CAP_BEAMFORMEE_STS_SHIFT)
#define IEEE80211_VHT_CAP_SOUNDING_DIMENSIONS_SHIFT 16
#define IEEE80211_VHT_CAP_SOUNDING_DIMENSIONS_MASK (7 << IEEE80211_VHT_CAP_SOUNDING_DIMENSIONS_SHIFT)
#define IEEE80211_VHT_CAP_MU_BEAMFORMER_CAPABLE 0x00080000
#define IEEE80211_VHT_CAP_MU_BEAMFORMEE_CAPABLE 0x00100000
#define IEEE80211_VHT_CAP_VHT_TXOP_PS 0x00200000
#define IEEE80211_VHT_CAP_HTC_VHT 0x00400000
#define IEEE80211_VHT_CAP_MAX_A_MPDU_LENGTH_EXPONENT_SHIFT 23
#define IEEE80211_VHT_CAP_MAX_A_MPDU_LENGTH_EXPONENT_MASK (7 << IEEE80211_VHT_CAP_MAX_A_MPDU_LENGTH_EXPONENT_SHIFT)
#define IEEE80211_VHT_CAP_VHT_LINK_ADAPTATION_VHT_UNSOL_MFB 0x08000000
#define IEEE80211_VHT_CAP_VHT_LINK_ADAPTATION_VHT_MRQ_MFB 0x0c000000
#define IEEE80211_VHT_CAP_RX_ANTENNA_PATTERN 0x10000000
#define IEEE80211_VHT_CAP_TX_ANTENNA_PATTERN 0x20000000
#define IEEE80211_VHT_CAP_EXT_NSS_BW_SHIFT 30
#define IEEE80211_VHT_CAP_EXT_NSS_BW_MASK 0xc0000000
#define IEEE80211_VHT_MAX_AMPDU_1024K 7

/* HE */
struct ieee80211_he_cap_elem { u8 mac_cap_info[6]; u8 phy_cap_info[11]; } __packed;
struct ieee80211_he_mcs_nss_supp { __le16 rx_mcs_80, tx_mcs_80, rx_mcs_160, tx_mcs_160, rx_mcs_80p80, tx_mcs_80p80; } __packed;
struct ieee80211_he_operation { __le32 he_oper_params; __le16 he_mcs_nss_set; u8 optional[0]; } __packed;
struct ieee80211_he_spr { u8 he_sr_control; u8 optional[0]; } __packed;
struct ieee80211_he_mu_edca_param_ac_rec { u8 aifsn, ecw_min_max, mu_edca_timer; } __packed;
struct ieee80211_mu_edca_param_set { u8 mu_qos_info; struct ieee80211_he_mu_edca_param_ac_rec ac_be, ac_bk, ac_vi, ac_vo; } __packed;
struct ieee80211_he_6ghz_capa { __le16 capa; } __packed;
#define IEEE80211_HE_6GHZ_CAP_MIN_MPDU_START 0x0007
#define IEEE80211_HE_6GHZ_CAP_MAX_AMPDU_LEN_EXP 0x0038
#define IEEE80211_HE_6GHZ_CAP_MAX_MPDU_LEN 0x00c0
#define IEEE80211_HE_6GHZ_CAP_SM_PS 0x0600
#define IEEE80211_HE_6GHZ_CAP_RD_RESPONDER 0x0800
#define IEEE80211_HE_6GHZ_CAP_RX_ANTPAT_CONS 0x1000
#define IEEE80211_HE_6GHZ_CAP_TX_ANTPAT_CONS 0x2000
#define IEEE80211_HE_MCS_SUPPORT_0_7 0
#define IEEE80211_HE_MCS_SUPPORT_0_9 1
#define IEEE80211_HE_MCS_SUPPORT_0_11 2
#define IEEE80211_HE_MCS_NOT_SUPPORTED 3
#define IEEE80211_HE_MAC_CAP0_HTC_HE 0x01
#define IEEE80211_HE_MAC_CAP0_TWT_REQ 0x02
#define IEEE80211_HE_MAC_CAP0_TWT_RES 0x04
#define IEEE80211_HE_MAC_CAP1_TF_MAC_PAD_DUR_0US 0x00
#define IEEE80211_HE_MAC_CAP1_TF_MAC_PAD_DUR_8US 0x04
#define IEEE80211_HE_MAC_CAP1_TF_MAC_PAD_DUR_16US 0x08
#define IEEE80211_HE_MAC_CAP1_TF_MAC_PAD_DUR_MASK 0x0c
#define IEEE80211_HE_MAC_CAP2_ALL_ACK 0x02
#define IEEE80211_HE_MAC_CAP2_TRS 0x04
#define IEEE80211_HE_MAC_CAP2_BSR 0x08
#define IEEE80211_HE_MAC_CAP2_BCAST_TWT 0x10
#define IEEE80211_HE_MAC_CAP2_32BIT_BA_BITMAP 0x20
#define IEEE80211_HE_MAC_CAP2_MU_CASCADING 0x40
#define IEEE80211_HE_MAC_CAP2_ACK_EN 0x80
#define IEEE80211_HE_MAC_CAP3_OMI_CONTROL 0x02
#define IEEE80211_HE_MAC_CAP3_OFDMA_RA 0x04
#define IEEE80211_HE_MAC_CAP3_MAX_AMPDU_LEN_EXP_MASK 0x18
#define IEEE80211_HE_MAC_CAP3_MAX_AMPDU_LEN_EXP_EXT_0 0x00
#define IEEE80211_HE_MAC_CAP3_MAX_AMPDU_LEN_EXP_EXT_1 0x08
#define IEEE80211_HE_MAC_CAP3_MAX_AMPDU_LEN_EXP_EXT_2 0x10
#define IEEE80211_HE_MAC_CAP3_MAX_AMPDU_LEN_EXP_EXT_3 0x18
#define IEEE80211_HE_MAC_CAP3_FLEX_TWT_SCHED 0x20
#define IEEE80211_HE_MAC_CAP3_RX_CTRL_FRAME_TO_MULTIBSS 0x40
#define IEEE80211_HE_MAC_CAP4_BSRP_BQRP_A_MPDU_AGG 0x01
#define IEEE80211_HE_MAC_CAP4_QTP 0x02
#define IEEE80211_HE_MAC_CAP4_BQR 0x04
#define IEEE80211_HE_MAC_CAP4_PSR_RESP 0x08
#define IEEE80211_HE_MAC_CAP4_NDP_FB_REP 0x10
#define IEEE80211_HE_MAC_CAP4_OPS 0x20
#define IEEE80211_HE_MAC_CAP4_AMSDU_IN_AMPDU 0x40
#define IEEE80211_HE_MAC_CAP4_MULTI_TID_AGG_TX_QOS_B39 0x80
#define IEEE80211_HE_MAC_CAP5_MULTI_TID_AGG_TX_QOS_B40 0x01
#define IEEE80211_HE_MAC_CAP5_MULTI_TID_AGG_TX_QOS_B41 0x02
#define IEEE80211_HE_MAC_CAP5_SUBCHAN_SELECTIVE_TRANSMISSION 0x04
#define IEEE80211_HE_MAC_CAP5_UL_2x996_TONE_RU 0x08
#define IEEE80211_HE_MAC_CAP5_OM_CTRL_UL_MU_DATA_DIS_RX 0x10
#define IEEE80211_HE_MAC_CAP5_HE_DYNAMIC_SM_PS 0x20
#define IEEE80211_HE_MAC_CAP5_PUNCTURED_SOUNDING 0x40
#define IEEE80211_HE_MAC_CAP5_HT_VHT_TRIG_FRAME_RX 0x80
#define IEEE80211_HE_PHY_CAP0_CHANNEL_WIDTH_SET_40MHZ_IN_2G 0x02
#define IEEE80211_HE_PHY_CAP0_CHANNEL_WIDTH_SET_40MHZ_80MHZ_IN_5G 0x04
#define IEEE80211_HE_PHY_CAP0_CHANNEL_WIDTH_SET_160MHZ_IN_5G 0x08
#define IEEE80211_HE_PHY_CAP0_CHANNEL_WIDTH_SET_80PLUS80_MHZ_IN_5G 0x10
#define IEEE80211_HE_PHY_CAP0_CHANNEL_WIDTH_SET_MASK_ALL 0x1e
#define IEEE80211_HE_PHY_CAP0_CHANNEL_WIDTH_SET_RU_MAPPING_IN_2G 0x20
#define IEEE80211_HE_PHY_CAP0_CHANNEL_WIDTH_SET_RU_MAPPING_IN_5G 0x40
#define IEEE80211_HE_PHY_CAP0_CHANNEL_WIDTH_SET_MASK 0xfe
#define IEEE80211_HE_PHY_CAP1_PREAMBLE_PUNC_RX_MASK 0x0f
#define IEEE80211_HE_PHY_CAP1_DEVICE_CLASS_A 0x10
#define IEEE80211_HE_PHY_CAP1_LDPC_CODING_IN_PAYLOAD 0x20
#define IEEE80211_HE_PHY_CAP1_HE_LTF_AND_GI_FOR_HE_PPDUS_0_8US 0x40
#define IEEE80211_HE_PHY_CAP1_MIDAMBLE_RX_TX_MAX_NSTS 0x80
#define IEEE80211_HE_PHY_CAP2_MIDAMBLE_RX_TX_MAX_NSTS 0x01
#define IEEE80211_HE_PHY_CAP2_NDP_4x_LTF_AND_3_2US 0x02
#define IEEE80211_HE_PHY_CAP2_STBC_TX_UNDER_80MHZ 0x04
#define IEEE80211_HE_PHY_CAP2_STBC_RX_UNDER_80MHZ 0x08
#define IEEE80211_HE_PHY_CAP2_DOPPLER_TX 0x10
#define IEEE80211_HE_PHY_CAP2_DOPPLER_RX 0x20
#define IEEE80211_HE_PHY_CAP2_UL_MU_FULL_MU_MIMO 0x40
#define IEEE80211_HE_PHY_CAP2_UL_MU_PARTIAL_MU_MIMO 0x80
#define IEEE80211_HE_PHY_CAP3_DCM_MAX_CONST_TX_NO_DCM 0x00
#define IEEE80211_HE_PHY_CAP3_DCM_MAX_CONST_TX_BPSK 0x01
#define IEEE80211_HE_PHY_CAP3_DCM_MAX_CONST_TX_QPSK 0x02
#define IEEE80211_HE_PHY_CAP3_DCM_MAX_CONST_TX_16_QAM 0x03
#define IEEE80211_HE_PHY_CAP3_DCM_MAX_CONST_TX_MASK 0x03
#define IEEE80211_HE_PHY_CAP3_DCM_MAX_TX_NSS_1 0x00
#define IEEE80211_HE_PHY_CAP3_DCM_MAX_TX_NSS_2 0x04
#define IEEE80211_HE_PHY_CAP3_DCM_MAX_CONST_RX_NO_DCM 0x00
#define IEEE80211_HE_PHY_CAP3_DCM_MAX_CONST_RX_BPSK 0x08
#define IEEE80211_HE_PHY_CAP3_DCM_MAX_CONST_RX_QPSK 0x10
#define IEEE80211_HE_PHY_CAP3_DCM_MAX_CONST_RX_16_QAM 0x18
#define IEEE80211_HE_PHY_CAP3_DCM_MAX_CONST_RX_MASK 0x18
#define IEEE80211_HE_PHY_CAP3_DCM_MAX_RX_NSS_1 0x00
#define IEEE80211_HE_PHY_CAP3_DCM_MAX_RX_NSS_2 0x20
#define IEEE80211_HE_PHY_CAP3_RX_PARTIAL_BW_SU_IN_20MHZ_MU 0x40
#define IEEE80211_HE_PHY_CAP3_SU_BEAMFORMER 0x80
#define IEEE80211_HE_PHY_CAP4_SU_BEAMFORMEE 0x01
#define IEEE80211_HE_PHY_CAP4_MU_BEAMFORMER 0x02
#define IEEE80211_HE_PHY_CAP4_BEAMFORMEE_MAX_STS_UNDER_80MHZ_4 0x0c
#define IEEE80211_HE_PHY_CAP4_BEAMFORMEE_MAX_STS_UNDER_80MHZ_8 0x1c
#define IEEE80211_HE_PHY_CAP4_BEAMFORMEE_MAX_STS_UNDER_80MHZ_MASK 0x1c
#define IEEE80211_HE_PHY_CAP4_BEAMFORMEE_MAX_STS_ABOVE_80MHZ_4 0x60
#define IEEE80211_HE_PHY_CAP4_BEAMFORMEE_MAX_STS_ABOVE_80MHZ_8 0xe0
#define IEEE80211_HE_PHY_CAP4_BEAMFORMEE_MAX_STS_ABOVE_80MHZ_MASK 0xe0
#define IEEE80211_HE_PHY_CAP5_BEAMFORMEE_NUM_SND_DIM_UNDER_80MHZ_2 0x01
#define IEEE80211_HE_PHY_CAP5_BEAMFORMEE_NUM_SND_DIM_UNDER_80MHZ_MASK 0x07
#define IEEE80211_HE_PHY_CAP5_BEAMFORMEE_NUM_SND_DIM_ABOVE_80MHZ_2 0x08
#define IEEE80211_HE_PHY_CAP5_BEAMFORMEE_NUM_SND_DIM_ABOVE_80MHZ_MASK 0x38
#define IEEE80211_HE_PHY_CAP5_NG16_SU_FEEDBACK 0x40
#define IEEE80211_HE_PHY_CAP5_NG16_MU_FEEDBACK 0x80
#define IEEE80211_HE_PHY_CAP6_CODEBOOK_SIZE_42_SU 0x01
#define IEEE80211_HE_PHY_CAP6_CODEBOOK_SIZE_75_MU 0x02
#define IEEE80211_HE_PHY_CAP6_TRIG_SU_BEAMFORMING_FB 0x04
#define IEEE80211_HE_PHY_CAP6_TRIG_MU_BEAMFORMING_PARTIAL_BW_FB 0x08
#define IEEE80211_HE_PHY_CAP6_TRIG_CQI_FB 0x10
#define IEEE80211_HE_PHY_CAP6_PARTIAL_BW_EXT_RANGE 0x20
#define IEEE80211_HE_PHY_CAP6_PARTIAL_BANDWIDTH_DL_MUMIMO 0x40
#define IEEE80211_HE_PHY_CAP6_PPE_THRESHOLD_PRESENT 0x80
#define IEEE80211_HE_PHY_CAP7_PSR_BASED_SR 0x01
#define IEEE80211_HE_PHY_CAP7_POWER_BOOST_FACTOR_SUPP 0x02
#define IEEE80211_HE_PHY_CAP7_HE_SU_MU_PPDU_4XLTF_AND_08_US_GI 0x04
#define IEEE80211_HE_PHY_CAP7_MAX_NC_1 0x08
#define IEEE80211_HE_PHY_CAP7_MAX_NC_MASK 0x38
#define IEEE80211_HE_PHY_CAP7_STBC_TX_ABOVE_80MHZ 0x40
#define IEEE80211_HE_PHY_CAP7_STBC_RX_ABOVE_80MHZ 0x80
#define IEEE80211_HE_PHY_CAP8_HE_ER_SU_PPDU_4XLTF_AND_08_US_GI 0x01
#define IEEE80211_HE_PHY_CAP8_20MHZ_IN_40MHZ_HE_PPDU_IN_2G 0x02
#define IEEE80211_HE_PHY_CAP8_20MHZ_IN_160MHZ_HE_PPDU 0x04
#define IEEE80211_HE_PHY_CAP8_80MHZ_IN_160MHZ_HE_PPDU 0x08
#define IEEE80211_HE_PHY_CAP8_HE_ER_SU_1XLTF_AND_08_US_GI 0x10
#define IEEE80211_HE_PHY_CAP8_MIDAMBLE_RX_TX_2X_AND_1XLTF 0x20
#define IEEE80211_HE_PHY_CAP8_DCM_MAX_RU_242 0x00
#define IEEE80211_HE_PHY_CAP8_DCM_MAX_RU_484 0x40
#define IEEE80211_HE_PHY_CAP8_DCM_MAX_RU_996 0x80
#define IEEE80211_HE_PHY_CAP8_DCM_MAX_RU_2x996 0xc0
#define IEEE80211_HE_PHY_CAP8_DCM_MAX_RU_MASK 0xc0
#define IEEE80211_HE_PHY_CAP9_LONGER_THAN_16_SIGB_OFDM_SYM 0x01
#define IEEE80211_HE_PHY_CAP9_NON_TRIGGERED_CQI_FEEDBACK 0x02
#define IEEE80211_HE_PHY_CAP9_TX_1024_QAM_LESS_THAN_242_TONE_RU 0x04
#define IEEE80211_HE_PHY_CAP9_RX_1024_QAM_LESS_THAN_242_TONE_RU 0x08
#define IEEE80211_HE_PHY_CAP9_RX_FULL_BW_SU_USING_MU_WITH_COMP_SIGB 0x10
#define IEEE80211_HE_PHY_CAP9_RX_FULL_BW_SU_USING_MU_WITH_NON_COMP_SIGB 0x20
#define IEEE80211_HE_PHY_CAP9_NOMINAL_PKT_PADDING_0US 0x0
#define IEEE80211_HE_PHY_CAP9_NOMINAL_PKT_PADDING_8US 0x1
#define IEEE80211_HE_PHY_CAP9_NOMINAL_PKT_PADDING_16US 0x2
#define IEEE80211_HE_PHY_CAP9_NOMINAL_PKT_PADDING_RESERVED 0x3
#define IEEE80211_HE_PHY_CAP9_NOMINAL_PKT_PADDING_POS 6
#define IEEE80211_HE_PHY_CAP9_NOMINAL_PKT_PADDING_MASK 0xc0
#define IEEE80211_HE_PHY_CAP10_HE_MU_M1RU_MAX_LTF 0x01
#define IEEE80211_PPE_THRES_NSS_POS 0
#define IEEE80211_PPE_THRES_NSS_MASK 7
#define IEEE80211_PPE_THRES_RU_INDEX_BITMASK_POS 3
#define IEEE80211_PPE_THRES_RU_INDEX_BITMASK_MASK 0x78
#define IEEE80211_PPE_THRES_INFO_PPET_SIZE 3
#define IEEE80211_PPE_THRES_INFO_HEADER_SIZE 7
#define IEEE80211_HE_OPERATION_DFLT_PE_DURATION_MASK 0x00000007
#define IEEE80211_HE_OPERATION_TWT_REQUIRED 0x00000008
#define IEEE80211_HE_OPERATION_RTS_THRESHOLD_MASK 0x00003ff0
#define IEEE80211_HE_OPERATION_RTS_THRESHOLD_OFFSET 4
#define IEEE80211_HE_OPERATION_VHT_OPER_INFO 0x00004000
#define IEEE80211_HE_OPERATION_CO_HOSTED_BSS 0x00008000
#define IEEE80211_HE_OPERATION_ER_SU_DISABLE 0x00010000
#define IEEE80211_HE_OPERATION_6GHZ_OP_INFO 0x00020000
#define IEEE80211_HE_OPERATION_BSS_COLOR_MASK 0x3f000000
#define IEEE80211_HE_OPERATION_BSS_COLOR_OFFSET 24
#define IEEE80211_HE_OPERATION_PARTIAL_BSS_COLOR 0x40000000
#define IEEE80211_HE_OPERATION_BSS_COLOR_DISABLED 0x80000000
#define IEEE80211_HE_SPR_NON_SRG_OBSS_PD_SR_DISALLOWED 0x02
#define IEEE80211_HE_SPR_SRG_INFORMATION_PRESENT 0x08

/* EHT */
struct ieee80211_eht_cap_elem_fixed { u8 mac_cap_info[2]; u8 phy_cap_info[9]; } __packed;
struct ieee80211_eht_cap_elem { struct ieee80211_eht_cap_elem_fixed fixed; u8 optional[0]; } __packed;
struct ieee80211_eht_mcs_nss_supp_20mhz_only {
    union { struct { u8 rx_tx_mcs7_max_nss, rx_tx_mcs9_max_nss, rx_tx_mcs11_max_nss, rx_tx_mcs13_max_nss; }; u8 rx_tx_max_nss[4]; };
} __packed;
struct ieee80211_eht_mcs_nss_supp_bw {
    union { struct { u8 rx_tx_mcs9_max_nss, rx_tx_mcs11_max_nss, rx_tx_mcs13_max_nss; }; u8 rx_tx_max_nss[3]; };
} __packed;
struct ieee80211_eht_mcs_nss_supp {
    union {
        struct ieee80211_eht_mcs_nss_supp_20mhz_only only_20mhz;
        struct { struct ieee80211_eht_mcs_nss_supp_bw _80, _160, _320; } __packed bw;
    } __packed;
} __packed;
struct ieee80211_eht_operation { u8 params; struct ieee80211_eht_mcs_nss_supp_20mhz_only basic_mcs_nss; u8 optional[0]; } __packed;
#define IEEE80211_EHT_MCS_NSS_RX 0x0f
#define IEEE80211_EHT_MCS_NSS_TX 0xf0
#define IEEE80211_EHT_MAC_CAP0_EPCS_PRIO_ACCESS 0x01
#define IEEE80211_EHT_MAC_CAP0_OM_CONTROL 0x02
#define IEEE80211_EHT_MAC_CAP0_TRIG_TXOP_SHARING_MODE1 0x04
#define IEEE80211_EHT_MAC_CAP0_TRIG_TXOP_SHARING_MODE2 0x08
#define IEEE80211_EHT_MAC_CAP0_RESTRICTED_TWT 0x10
#define IEEE80211_EHT_MAC_CAP0_SCS_TRAFFIC_DESC 0x20
#define IEEE80211_EHT_MAC_CAP0_MAX_MPDU_LEN_MASK 0xc0
#define IEEE80211_EHT_MAC_CAP0_MAX_MPDU_LEN_3895 0
#define IEEE80211_EHT_MAC_CAP0_MAX_MPDU_LEN_7991 1
#define IEEE80211_EHT_MAC_CAP0_MAX_MPDU_LEN_11454 2
#define IEEE80211_EHT_MAC_CAP1_MAX_AMPDU_LEN_MASK 0x01
#define IEEE80211_EHT_PHY_CAP0_320MHZ_IN_6GHZ 0x02
#define IEEE80211_EHT_PHY_CAP0_242_TONE_RU_GT20MHZ 0x04
#define IEEE80211_EHT_PHY_CAP0_NDP_4_EHT_LFT_32_GI 0x08
#define IEEE80211_EHT_PHY_CAP0_PARTIAL_BW_UL_MU_MIMO 0x10
#define IEEE80211_EHT_PHY_CAP0_SU_BEAMFORMER 0x20
#define IEEE80211_EHT_PHY_CAP0_SU_BEAMFORMEE 0x40
#define IEEE80211_EHT_PHY_CAP0_BEAMFORMEE_SS_80MHZ_MASK 0x80
#define IEEE80211_EHT_PHY_CAP1_BEAMFORMEE_SS_80MHZ_MASK 0x03
#define IEEE80211_EHT_PHY_CAP1_BEAMFORMEE_SS_160MHZ_MASK 0x1c
#define IEEE80211_EHT_PHY_CAP1_BEAMFORMEE_SS_320MHZ_MASK 0xe0
#define IEEE80211_EHT_PHY_CAP2_SOUNDING_DIM_80MHZ_MASK 0x07
#define IEEE80211_EHT_PHY_CAP2_SOUNDING_DIM_160MHZ_MASK 0x38
#define IEEE80211_EHT_PHY_CAP2_SOUNDING_DIM_320MHZ_MASK 0xc0
#define IEEE80211_EHT_PHY_CAP3_SOUNDING_DIM_320MHZ_MASK 0x01
#define IEEE80211_EHT_PHY_CAP3_NG_16_SU_FEEDBACK 0x02
#define IEEE80211_EHT_PHY_CAP3_NG_16_MU_FEEDBACK 0x04
#define IEEE80211_EHT_PHY_CAP3_CODEBOOK_4_2_SU_FDBK 0x08
#define IEEE80211_EHT_PHY_CAP3_CODEBOOK_7_5_MU_FDBK 0x10
#define IEEE80211_EHT_PHY_CAP3_TRIG_SU_BF_FDBK 0x20
#define IEEE80211_EHT_PHY_CAP3_TRIG_MU_BF_PART_BW_FDBK 0x40
#define IEEE80211_EHT_PHY_CAP3_TRIG_CQI_FDBK 0x80
#define IEEE80211_EHT_PHY_CAP4_PART_BW_DL_MU_MIMO 0x01
#define IEEE80211_EHT_PHY_CAP4_PSR_SR_SUPP 0x02
#define IEEE80211_EHT_PHY_CAP4_POWER_BOOST_FACT_SUPP 0x04
#define IEEE80211_EHT_PHY_CAP4_EHT_MU_PPDU_4_EHT_LTF_08_GI 0x08
#define IEEE80211_EHT_PHY_CAP4_MAX_NC_MASK 0xf0
#define IEEE80211_EHT_PHY_CAP5_NON_TRIG_CQI_FEEDBACK 0x01
#define IEEE80211_EHT_PHY_CAP5_TX_LESS_242_TONE_RU_SUPP 0x02
#define IEEE80211_EHT_PHY_CAP5_RX_LESS_242_TONE_RU_SUPP 0x04
#define IEEE80211_EHT_PHY_CAP5_PPE_THRESHOLD_PRESENT 0x08
#define IEEE80211_EHT_PHY_CAP5_COMMON_NOMINAL_PKT_PAD_MASK 0x30
#define IEEE80211_EHT_PHY_CAP5_COMMON_NOMINAL_PKT_PAD_0US 0
#define IEEE80211_EHT_PHY_CAP5_COMMON_NOMINAL_PKT_PAD_8US 1
#define IEEE80211_EHT_PHY_CAP5_COMMON_NOMINAL_PKT_PAD_16US 2
#define IEEE80211_EHT_PHY_CAP5_COMMON_NOMINAL_PKT_PAD_20US 3
#define IEEE80211_EHT_PHY_CAP5_MAX_NUM_SUPP_EHT_LTF_MASK 0xc0
#define IEEE80211_EHT_PHY_CAP6_MAX_NUM_SUPP_EHT_LTF_MASK 0x07
#define IEEE80211_EHT_PHY_CAP6_MCS15_SUPP_MASK 0x78
#define IEEE80211_EHT_PHY_CAP6_EHT_DUP_6GHZ_SUPP 0x80
#define IEEE80211_EHT_PHY_CAP7_20MHZ_STA_RX_NDP_WIDER_BW 0x01
#define IEEE80211_EHT_PHY_CAP7_NON_OFDMA_UL_MU_MIMO_80MHZ 0x02
#define IEEE80211_EHT_PHY_CAP7_NON_OFDMA_UL_MU_MIMO_160MHZ 0x04
#define IEEE80211_EHT_PHY_CAP7_NON_OFDMA_UL_MU_MIMO_320MHZ 0x08
#define IEEE80211_EHT_PHY_CAP7_MU_BEAMFORMER_80MHZ 0x10
#define IEEE80211_EHT_PHY_CAP7_MU_BEAMFORMER_160MHZ 0x20
#define IEEE80211_EHT_PHY_CAP7_MU_BEAMFORMER_320MHZ 0x40
#define IEEE80211_EHT_PHY_CAP7_TB_SOUNDING_FDBK_RATE_LIMIT 0x80
#define IEEE80211_EHT_PHY_CAP8_RX_1024QAM_WIDER_BW_DL_OFDMA 0x01
#define IEEE80211_EHT_PHY_CAP8_RX_4096QAM_WIDER_BW_DL_OFDMA 0x02
#define IEEE80211_EHT_PPE_THRES_MAX_LEN 32
#define IEEE80211_EML_CAP_EMLSR_SUPP 0x0001
#define IEEE80211_EML_CAP_EMLSR_PADDING_DELAY 0x000e
#define IEEE80211_EML_CAP_EMLSR_TRANSITION_DELAY 0x0070
#define IEEE80211_EML_CAP_EML_PADDING_DELAY IEEE80211_EML_CAP_EMLSR_PADDING_DELAY
#define IEEE80211_EML_CAP_EML_TRANSITION_DELAY IEEE80211_EML_CAP_EMLSR_TRANSITION_DELAY
#define IEEE80211_EML_CAP_EMLMR_SUPPORT 0x0080
#define IEEE80211_EML_CAP_TRANSITION_TIMEOUT 0x7800
#define IEEE80211_MLD_CAP_OP_MAX_SIMUL_LINKS 0x000f
#define IEEE80211_MLD_CAP_OP_TID_TO_LINK_MAP_NEG_SUPP 0x0060
#define IEEE80211_MLD_CAP_OP_LINK_RECONF_SUPPORT 0x2000
struct ieee80211_twt_params { __le16 req_type; __le64 twt; u8 min_twt_dur; __le16 mantissa; u8 channel; } __packed;
struct ieee80211_twt_setup { u8 dialog_token, element_id, length, control; u8 params[0]; } __packed;
enum ieee80211_twt_setup_cmd { TWT_SETUP_CMD_REQUEST, TWT_SETUP_CMD_SUGGEST, TWT_SETUP_CMD_DEMAND, TWT_SETUP_CMD_GROUPING,
                               TWT_SETUP_CMD_ACCEPT, TWT_SETUP_CMD_ALTERNATE, TWT_SETUP_CMD_DICTATE, TWT_SETUP_CMD_REJECT };
#define IEEE80211_TWT_CONTROL_NDP BIT(0)
#define IEEE80211_TWT_CONTROL_RESP_MODE BIT(1)
#define IEEE80211_TWT_CONTROL_NEG_TYPE_BROADCAST BIT(3)
#define IEEE80211_TWT_CONTROL_RX_DISABLED BIT(4)
#define IEEE80211_TWT_CONTROL_WAKE_DUR_UNIT BIT(5)
#define IEEE80211_TWT_REQTYPE_REQUEST BIT(0)
#define IEEE80211_TWT_REQTYPE_SETUP_CMD GENMASK(3, 1)
#define IEEE80211_TWT_REQTYPE_TRIGGER BIT(4)
#define IEEE80211_TWT_REQTYPE_IMPLICIT BIT(5)
#define IEEE80211_TWT_REQTYPE_FLOWTYPE BIT(6)
#define IEEE80211_TWT_REQTYPE_FLOWID GENMASK(9, 7)
#define IEEE80211_TWT_REQTYPE_WAKE_INT_EXP GENMASK(14, 10)
#define IEEE80211_TWT_REQTYPE_PROTECTION BIT(15)
#define WLAN_MEMBERSHIP_LEN 8
#define WLAN_USER_POSITION_LEN 16
#define IEEE80211_P2P_NOA_DESC_MAX 4
struct ieee80211_p2p_noa_desc { u8 count; __le32 duration, interval, start_time; } __packed;
struct ieee80211_p2p_noa_attr { u8 index, oppps_ctwindow; struct ieee80211_p2p_noa_desc desc[IEEE80211_P2P_NOA_DESC_MAX]; } __packed;
#define IEEE80211_P2P_OPPPS_ENABLE_BIT BIT(7)
#define IEEE80211_P2P_OPPPS_CTWINDOW_MASK 0x7F
enum ieee80211_ap_reg_power { IEEE80211_REG_UNSET_AP, IEEE80211_REG_LPI_AP, IEEE80211_REG_SP_AP, IEEE80211_REG_VLP_AP };
enum ieee80211_client_reg_power { IEEE80211_REG_UNSET_CLIENT, IEEE80211_REG_DEFAULT_CLIENT, IEEE80211_REG_SUBORDINATE_CLIENT };
typedef u32 codel_time_t;

/* ---- net/ieee80211_radiotap.h: mt76 fills these for monitor interfaces (never used here) ---- */
struct ieee80211_radiotap_he { __le16 data1, data2, data3, data4, data5, data6; };
struct ieee80211_radiotap_he_mu { __le16 flags1, flags2; u8 ru_ch1[4]; u8 ru_ch2[4]; };
struct ieee80211_radiotap_tlv { __le16 type, len; u8 data[0]; } __packed;
struct ieee80211_radiotap_eht_usig { __le32 common, value, mask; } __packed;
struct ieee80211_radiotap_eht { __le32 known; __le32 data[9]; __le32 user_info[0]; } __packed;
#define IEEE80211_RADIOTAP_EHT_USIG 33
#define IEEE80211_RADIOTAP_EHT 34
#define IEEE80211_RADIOTAP_TIMESTAMP_UNIT_US 0x0001
#define IEEE80211_RADIOTAP_TIMESTAMP_SPOS_PLCP_SIG_ACQ 0x0000
#define IEEE80211_RADIOTAP_HE_DATA1_FORMAT_SU 0x0000
#define IEEE80211_RADIOTAP_HE_DATA1_FORMAT_EXT_SU 0x0001
#define IEEE80211_RADIOTAP_HE_DATA1_FORMAT_MU 0x0002
#define IEEE80211_RADIOTAP_HE_DATA1_FORMAT_TRIG 0x0003
#define IEEE80211_RADIOTAP_HE_DATA1_BSS_COLOR_KNOWN 0x0004
#define IEEE80211_RADIOTAP_HE_DATA1_BEAM_CHANGE_KNOWN 0x0008
#define IEEE80211_RADIOTAP_HE_DATA1_UL_DL_KNOWN 0x0010
#define IEEE80211_RADIOTAP_HE_DATA1_DATA_MCS_KNOWN 0x0020
#define IEEE80211_RADIOTAP_HE_DATA1_DATA_DCM_KNOWN 0x0040
#define IEEE80211_RADIOTAP_HE_DATA1_CODING_KNOWN 0x0080
#define IEEE80211_RADIOTAP_HE_DATA1_LDPC_XSYMSEG_KNOWN 0x0100
#define IEEE80211_RADIOTAP_HE_DATA1_STBC_KNOWN 0x0200
#define IEEE80211_RADIOTAP_HE_DATA1_SPTL_REUSE_KNOWN 0x0400
#define IEEE80211_RADIOTAP_HE_DATA1_SPTL_REUSE2_KNOWN 0x0800
#define IEEE80211_RADIOTAP_HE_DATA1_SPTL_REUSE3_KNOWN 0x1000
#define IEEE80211_RADIOTAP_HE_DATA1_SPTL_REUSE4_KNOWN 0x2000
#define IEEE80211_RADIOTAP_HE_DATA1_BW_RU_ALLOC_KNOWN 0x4000
#define IEEE80211_RADIOTAP_HE_DATA1_DOPPLER_KNOWN 0x8000
#define IEEE80211_RADIOTAP_HE_DATA2_PRISEC_80_KNOWN 0x0001
#define IEEE80211_RADIOTAP_HE_DATA2_GI_KNOWN 0x0002
#define IEEE80211_RADIOTAP_HE_DATA2_NUM_LTF_SYMS_KNOWN 0x0004
#define IEEE80211_RADIOTAP_HE_DATA2_PRE_FEC_PAD_KNOWN 0x0008
#define IEEE80211_RADIOTAP_HE_DATA2_TXBF_KNOWN 0x0010
#define IEEE80211_RADIOTAP_HE_DATA2_PE_DISAMBIG_KNOWN 0x0020
#define IEEE80211_RADIOTAP_HE_DATA2_TXOP_KNOWN 0x0040
#define IEEE80211_RADIOTAP_HE_DATA2_MIDAMBLE_KNOWN 0x0080
#define IEEE80211_RADIOTAP_HE_DATA2_RU_OFFSET 0x3f00
#define IEEE80211_RADIOTAP_HE_DATA2_RU_OFFSET_KNOWN 0x4000
#define IEEE80211_RADIOTAP_HE_DATA2_PRISEC_80_SEC 0x8000
#define IEEE80211_RADIOTAP_HE_DATA3_BSS_COLOR 0x003f
#define IEEE80211_RADIOTAP_HE_DATA3_BEAM_CHANGE 0x0040
#define IEEE80211_RADIOTAP_HE_DATA3_UL_DL 0x0080
#define IEEE80211_RADIOTAP_HE_DATA3_DATA_MCS 0x0f00
#define IEEE80211_RADIOTAP_HE_DATA3_DATA_DCM 0x1000
#define IEEE80211_RADIOTAP_HE_DATA3_CODING 0x2000
#define IEEE80211_RADIOTAP_HE_DATA3_LDPC_XSYMSEG 0x4000
#define IEEE80211_RADIOTAP_HE_DATA3_STBC 0x8000
#define IEEE80211_RADIOTAP_HE_DATA4_SU_MU_SPTL_REUSE 0x000f
#define IEEE80211_RADIOTAP_HE_DATA4_MU_STA_ID 0x7ff0
#define IEEE80211_RADIOTAP_HE_DATA4_TB_SPTL_REUSE1 0x000f
#define IEEE80211_RADIOTAP_HE_DATA4_TB_SPTL_REUSE2 0x00f0
#define IEEE80211_RADIOTAP_HE_DATA4_TB_SPTL_REUSE3 0x0f00
#define IEEE80211_RADIOTAP_HE_DATA4_TB_SPTL_REUSE4 0xf000
#define IEEE80211_RADIOTAP_HE_DATA5_DATA_BW_RU_ALLOC 0x000f
#define IEEE80211_RADIOTAP_HE_DATA5_DATA_BW_RU_ALLOC_20MHZ 0
#define IEEE80211_RADIOTAP_HE_DATA5_DATA_BW_RU_ALLOC_40MHZ 1
#define IEEE80211_RADIOTAP_HE_DATA5_DATA_BW_RU_ALLOC_80MHZ 2
#define IEEE80211_RADIOTAP_HE_DATA5_DATA_BW_RU_ALLOC_160MHZ 3
#define IEEE80211_RADIOTAP_HE_DATA5_DATA_BW_RU_ALLOC_26T 4
#define IEEE80211_RADIOTAP_HE_DATA5_DATA_BW_RU_ALLOC_52T 5
#define IEEE80211_RADIOTAP_HE_DATA5_DATA_BW_RU_ALLOC_106T 6
#define IEEE80211_RADIOTAP_HE_DATA5_DATA_BW_RU_ALLOC_242T 7
#define IEEE80211_RADIOTAP_HE_DATA5_GI 0x0030
#define IEEE80211_RADIOTAP_HE_DATA5_LTF_SIZE 0x00c0
#define IEEE80211_RADIOTAP_HE_DATA5_NUM_LTF_SYMS 0x0700
#define IEEE80211_RADIOTAP_HE_DATA5_PRE_FEC_PAD 0x3000
#define IEEE80211_RADIOTAP_HE_DATA5_TXBF 0x4000
#define IEEE80211_RADIOTAP_HE_DATA5_PE_DISAMBIG 0x8000
#define IEEE80211_RADIOTAP_HE_DATA6_NSTS 0x000f
#define IEEE80211_RADIOTAP_HE_DATA6_DOPPLER 0x0010
#define IEEE80211_RADIOTAP_HE_DATA6_TXOP 0x7f00
#define IEEE80211_RADIOTAP_HE_DATA6_MIDAMBLE_PDCTY 0x8000
#define IEEE80211_RADIOTAP_HE_MU_FLAGS1_SIG_B_MCS 0x000f
#define IEEE80211_RADIOTAP_HE_MU_FLAGS1_SIG_B_MCS_KNOWN 0x0010
#define IEEE80211_RADIOTAP_HE_MU_FLAGS1_SIG_B_DCM 0x0020
#define IEEE80211_RADIOTAP_HE_MU_FLAGS1_SIG_B_DCM_KNOWN 0x0040
#define IEEE80211_RADIOTAP_HE_MU_FLAGS1_CH2_CENTER_26T_RU_KNOWN 0x0080
#define IEEE80211_RADIOTAP_HE_MU_FLAGS1_CH1_RU_KNOWN 0x0100
#define IEEE80211_RADIOTAP_HE_MU_FLAGS1_CH2_RU_KNOWN 0x0200
#define IEEE80211_RADIOTAP_HE_MU_FLAGS1_CH1_CENTER_26T_RU_KNOWN 0x1000
#define IEEE80211_RADIOTAP_HE_MU_FLAGS1_CH1_CENTER_26T_RU 0x2000
#define IEEE80211_RADIOTAP_HE_MU_FLAGS1_SIG_B_COMP_KNOWN 0x4000
#define IEEE80211_RADIOTAP_HE_MU_FLAGS1_SIG_B_SYMS_USERS_KNOWN 0x8000
#define IEEE80211_RADIOTAP_HE_MU_FLAGS2_BW_FROM_SIG_A_BW 0x0003
#define IEEE80211_RADIOTAP_HE_MU_FLAGS2_BW_FROM_SIG_A_BW_KNOWN 0x0004
#define IEEE80211_RADIOTAP_HE_MU_FLAGS2_SIG_B_COMP 0x0008
#define IEEE80211_RADIOTAP_HE_MU_FLAGS2_SIG_B_SYMS_USERS 0x00f0
#define IEEE80211_RADIOTAP_HE_MU_FLAGS2_PUNC_FROM_SIG_A_BW 0x0300
#define IEEE80211_RADIOTAP_HE_MU_FLAGS2_PUNC_FROM_SIG_A_BW_KNOWN 0x0400
#define IEEE80211_RADIOTAP_HE_MU_FLAGS2_CH2_CTR_26T_RU 0x0800
#define IEEE80211_RADIOTAP_EHT_KNOWN_SPATIAL_REUSE 0x00000002
#define IEEE80211_RADIOTAP_EHT_KNOWN_GI 0x00000004
#define IEEE80211_RADIOTAP_EHT_KNOWN_EHT_LTF 0x00000010
#define IEEE80211_RADIOTAP_EHT_KNOWN_LDPC_EXTRA_SYM_OM 0x00000020
#define IEEE80211_RADIOTAP_EHT_KNOWN_PE_DISAMBIGUITY_OM 0x00000080
#define IEEE80211_RADIOTAP_EHT_KNOWN_NSS_S 0x00020000
#define IEEE80211_RADIOTAP_EHT_DATA0_SPATIAL_REUSE 0x00000078
#define IEEE80211_RADIOTAP_EHT_DATA0_GI 0x00000180
#define IEEE80211_RADIOTAP_EHT_DATA0_LTF 0x00000600
#define IEEE80211_RADIOTAP_EHT_DATA0_LDPC_EXTRA_SYM_OM 0x00004000
#define IEEE80211_RADIOTAP_EHT_DATA0_PE_DISAMBIGUITY_OM 0x00010000
#define IEEE80211_RADIOTAP_EHT_DATA7_NSS_S 0x0000f000
#define IEEE80211_RADIOTAP_EHT_USER_INFO_STA_ID_KNOWN 0x00000001
#define IEEE80211_RADIOTAP_EHT_USER_INFO_MCS_KNOWN 0x00000002
#define IEEE80211_RADIOTAP_EHT_USER_INFO_CODING_KNOWN 0x00000004
#define IEEE80211_RADIOTAP_EHT_USER_INFO_NSS_KNOWN_O 0x00000010
#define IEEE80211_RADIOTAP_EHT_USER_INFO_BEAMFORMING_KNOWN_O 0x00000020
#define IEEE80211_RADIOTAP_EHT_USER_INFO_DATA_FOR_USER 0x00000080
#define IEEE80211_RADIOTAP_EHT_USER_INFO_STA_ID 0x0007ff00
#define IEEE80211_RADIOTAP_EHT_USER_INFO_CODING 0x00080000
#define IEEE80211_RADIOTAP_EHT_USER_INFO_MCS 0x00f00000
#define IEEE80211_RADIOTAP_EHT_USER_INFO_NSS_O 0x0f000000
#define IEEE80211_RADIOTAP_EHT_USER_INFO_BEAMFORMING_O 0x20000000
#define IEEE80211_RADIOTAP_EHT_USIG_COMMON_PHY_VER_KNOWN 0x00000001
#define IEEE80211_RADIOTAP_EHT_USIG_COMMON_BW_KNOWN 0x00000002
#define IEEE80211_RADIOTAP_EHT_USIG_COMMON_UL_DL_KNOWN 0x00000004
#define IEEE80211_RADIOTAP_EHT_USIG_COMMON_BSS_COLOR_KNOWN 0x00000008
#define IEEE80211_RADIOTAP_EHT_USIG_COMMON_TXOP_KNOWN 0x00000010
#define IEEE80211_RADIOTAP_EHT_USIG_COMMON_PHY_VER 0x00007000
#define IEEE80211_RADIOTAP_EHT_USIG_COMMON_BW 0x00038000
#define IEEE80211_RADIOTAP_EHT_USIG_COMMON_UL_DL 0x00040000
#define IEEE80211_RADIOTAP_EHT_USIG_COMMON_BSS_COLOR 0x01f80000
#define IEEE80211_RADIOTAP_EHT_USIG_COMMON_TXOP 0xfe000000

/* ---- net/cfg80211.h ---- */
#define IEEE80211_NUM_ACS 4
enum ieee80211_channel_flags {
    IEEE80211_CHAN_DISABLED = BIT(0), IEEE80211_CHAN_NO_IR = BIT(1), IEEE80211_CHAN_PSD = BIT(2),
    IEEE80211_CHAN_RADAR = BIT(3), IEEE80211_CHAN_NO_HT40PLUS = BIT(4), IEEE80211_CHAN_NO_HT40MINUS = BIT(5),
    IEEE80211_CHAN_NO_OFDM = BIT(6), IEEE80211_CHAN_NO_80MHZ = BIT(7), IEEE80211_CHAN_NO_160MHZ = BIT(8),
    IEEE80211_CHAN_INDOOR_ONLY = BIT(9), IEEE80211_CHAN_IR_CONCURRENT = BIT(10), IEEE80211_CHAN_NO_20MHZ = BIT(11),
    IEEE80211_CHAN_NO_10MHZ = BIT(12), IEEE80211_CHAN_NO_HE = BIT(13), IEEE80211_CHAN_NO_320MHZ = BIT(19),
    IEEE80211_CHAN_NO_EHT = BIT(20), IEEE80211_CHAN_DFS_CONCURRENT = BIT(21), IEEE80211_CHAN_NO_6GHZ_VLP_CLIENT = BIT(22),
    IEEE80211_CHAN_NO_6GHZ_AFC_CLIENT = BIT(23), IEEE80211_CHAN_CAN_MONITOR = BIT(24), IEEE80211_CHAN_ALLOW_6GHZ_VLP_AP = BIT(25),
    IEEE80211_CHAN_NO_UHR = BIT(28)
};
#define IEEE80211_CHAN_NO_HT40 (IEEE80211_CHAN_NO_HT40PLUS | IEEE80211_CHAN_NO_HT40MINUS)
#define IEEE80211_DFS_MIN_CAC_TIME_MS 60000
#define IEEE80211_DFS_MIN_NOP_TIME_MS (30 * 60 * 1000)
struct ieee80211_channel {
    enum nl80211_band band;
    u32 center_freq;
    u16 freq_offset;
    u16 hw_value;
    u32 flags;
    int max_antenna_gain;
    int max_power;
    int max_reg_power;
    bool beacon_found;
    u32 orig_flags;
    int orig_mag, orig_mpwr;
    enum nl80211_dfs_state dfs_state;
    unsigned long dfs_state_entered;
    unsigned int dfs_cac_ms;
    s8 psd;
};
enum ieee80211_rate_flags { IEEE80211_RATE_SHORT_PREAMBLE = BIT(0), IEEE80211_RATE_MANDATORY_A = BIT(1),
                            IEEE80211_RATE_MANDATORY_B = BIT(2), IEEE80211_RATE_MANDATORY_G = BIT(3),
                            IEEE80211_RATE_ERP_G = BIT(4), IEEE80211_RATE_SUPPORTS_5MHZ = BIT(5),
                            IEEE80211_RATE_SUPPORTS_10MHZ = BIT(6) };
struct ieee80211_rate { u32 flags; u16 bitrate; u16 hw_value, hw_value_short; };
struct ieee80211_sta_ht_cap { u16 cap; bool ht_supported; u8 ampdu_factor; u8 ampdu_density; struct ieee80211_mcs_info mcs; };
struct ieee80211_sta_vht_cap { bool vht_supported; u32 cap; struct ieee80211_vht_mcs_info vht_mcs; };
#define IEEE80211_HE_PPE_THRES_MAX_LEN 25
struct ieee80211_sta_he_cap { bool has_he; struct ieee80211_he_cap_elem he_cap_elem; struct ieee80211_he_mcs_nss_supp he_mcs_nss_supp;
                              u8 ppe_thres[IEEE80211_HE_PPE_THRES_MAX_LEN]; };
struct ieee80211_sta_eht_cap { bool has_eht; struct ieee80211_eht_cap_elem_fixed eht_cap_elem;
                               struct ieee80211_eht_mcs_nss_supp eht_mcs_nss_supp; u8 eht_ppe_thres[IEEE80211_EHT_PPE_THRES_MAX_LEN]; };
struct ieee80211_sta_s1g_cap { bool s1g; u8 cap[10]; u8 nss_mcs[5]; };
struct ieee80211_sta_uhr_cap { bool has_uhr; u8 cap[8]; };
struct ieee80211_sta_edmg_cap { u8 channels, bw_config; };
struct ieee80211_sband_iftype_data {
    u16 types_mask;
    struct ieee80211_sta_he_cap he_cap;
    struct ieee80211_he_6ghz_capa he_6ghz_capa;
    struct ieee80211_sta_eht_cap eht_cap;
    struct ieee80211_sta_uhr_cap uhr_cap;
    struct { const u8* data; unsigned int len; } vendor_elems;
};
struct ieee80211_supported_band {
    struct ieee80211_channel* channels;
    struct ieee80211_rate* bitrates;
    enum nl80211_band band;
    int n_channels, n_bitrates;
    struct ieee80211_sta_ht_cap ht_cap;
    struct ieee80211_sta_vht_cap vht_cap;
    struct ieee80211_sta_s1g_cap s1g_cap;
    struct ieee80211_sta_edmg_cap edmg_cap;
    u16 n_iftype_data;
    const struct ieee80211_sband_iftype_data* iftype_data;
};
#define for_each_sband_iftype_data(sband, i, iftd) \
    for (i = 0; i < (sband)->n_iftype_data && ((iftd) = &(sband)->iftype_data[i]); i++)
static inline const struct ieee80211_sband_iftype_data* ieee80211_get_sband_iftype_data(const struct ieee80211_supported_band* s,
                                                                                         u8 iftype)
{
    int i;
    for (i = 0; i < s->n_iftype_data; i++)
        if (s->iftype_data[i].types_mask & BIT(iftype))
            return &s->iftype_data[i];
    return 0;
}
#define _ieee80211_set_sband_iftype_data(s, d, n) ((s)->iftype_data = (d), (s)->n_iftype_data = (n))
#define ieee80211_set_sband_iftype_data(s, d) _ieee80211_set_sband_iftype_data(s, d, ARRAY_SIZE(d))
static inline const struct ieee80211_sta_he_cap* ieee80211_get_he_iftype_cap(const struct ieee80211_supported_band* s, u8 t)
{
    const struct ieee80211_sband_iftype_data* d = ieee80211_get_sband_iftype_data(s, t);
    return d && d->he_cap.has_he ? &d->he_cap : 0;
}
static inline const struct ieee80211_sta_eht_cap* ieee80211_get_eht_iftype_cap(const struct ieee80211_supported_band* s, u8 t)
{
    const struct ieee80211_sband_iftype_data* d = ieee80211_get_sband_iftype_data(s, t);
    return d && d->eht_cap.has_eht ? &d->eht_cap : 0;
}
static inline __le16 ieee80211_get_he_6ghz_capa(const struct ieee80211_supported_band* s, int t)
{
    const struct ieee80211_sband_iftype_data* d = ieee80211_get_sband_iftype_data(s, (u8)t);
    return d ? d->he_6ghz_capa.capa : 0;
}
struct cfg80211_chan_def {
    struct ieee80211_channel* chan;
    enum nl80211_chan_width width;
    u32 center_freq1, center_freq2;
    struct { u8 channels, bw_config; } edmg;
    u16 freq1_offset;
    u16 punctured;
    bool npca;
    u32 npca_chan;
};
enum nl80211_channel_type_k { NL80211_CHAN_TYPE_K_DUMMY };
int ieee80211_channel_to_freq_khz(int chan, enum nl80211_band band);
static inline int ieee80211_channel_to_frequency(int chan, enum nl80211_band band)
{
    return ieee80211_channel_to_freq_khz(chan, band) / 1000;
}
int ieee80211_freq_khz_to_channel(u32 freq);
#define ieee80211_frequency_to_channel(f) ieee80211_freq_khz_to_channel((u32)(f) * 1000)
struct wiphy;
struct ieee80211_channel* ieee80211_get_channel_khz(struct wiphy* w, u32 freq);
#define ieee80211_get_channel(w, f) ieee80211_get_channel_khz(w, (u32)(f) * 1000)
void cfg80211_chandef_create(struct cfg80211_chan_def* c, struct ieee80211_channel* ch, enum nl80211_channel_type t);
bool cfg80211_chandef_valid(const struct cfg80211_chan_def* c);
static inline bool cfg80211_chandef_identical(const struct cfg80211_chan_def* a, const struct cfg80211_chan_def* b)
{
    return a->chan == b->chan && a->width == b->width && a->center_freq1 == b->center_freq1 && a->center_freq2 == b->center_freq2
           && a->punctured == b->punctured;
}
static inline enum nl80211_channel_type cfg80211_get_chandef_type(const struct cfg80211_chan_def* c)
{
    switch (c->width) {
    case NL80211_CHAN_WIDTH_20_NOHT: return NL80211_CHAN_NO_HT;
    case NL80211_CHAN_WIDTH_20: return NL80211_CHAN_HT20;
    case NL80211_CHAN_WIDTH_40: return c->center_freq1 > c->chan->center_freq ? NL80211_CHAN_HT40PLUS : NL80211_CHAN_HT40MINUS;
    default: return NL80211_CHAN_NO_HT;
    }
}
bool cfg80211_chandef_usable(struct wiphy* w, const struct cfg80211_chan_def* c, u32 prohibited);
bool cfg80211_reg_can_beacon(struct wiphy* w, struct cfg80211_chan_def* c, enum nl80211_iftype t);
static inline int nl80211_chan_width_to_mhz(enum nl80211_chan_width w)
{
    switch (w) {
    case NL80211_CHAN_WIDTH_5: return 5;
    case NL80211_CHAN_WIDTH_10: return 10;
    case NL80211_CHAN_WIDTH_40: return 40;
    case NL80211_CHAN_WIDTH_80P80:
    case NL80211_CHAN_WIDTH_80: return 80;
    case NL80211_CHAN_WIDTH_160: return 160;
    case NL80211_CHAN_WIDTH_320: return 320;
    default: return 20;
    }
}
#define cfg80211_chandef_get_width(c) nl80211_chan_width_to_mhz((c)->width)
enum rate_info_flags { RATE_INFO_FLAGS_MCS = BIT(0), RATE_INFO_FLAGS_VHT_MCS = BIT(1), RATE_INFO_FLAGS_SHORT_GI = BIT(2),
                       RATE_INFO_FLAGS_DMG = BIT(3), RATE_INFO_FLAGS_HE_MCS = BIT(4), RATE_INFO_FLAGS_EDMG = BIT(5),
                       RATE_INFO_FLAGS_EXTENDED_SC_DMG = BIT(6), RATE_INFO_FLAGS_EHT_MCS = BIT(7),
                       RATE_INFO_FLAGS_S1G_MCS = BIT(8), RATE_INFO_FLAGS_UHR_MCS = BIT(9) };
enum rate_info_bw { RATE_INFO_BW_20 = 0, RATE_INFO_BW_5, RATE_INFO_BW_10, RATE_INFO_BW_40, RATE_INFO_BW_80, RATE_INFO_BW_160,
                    RATE_INFO_BW_HE_RU, RATE_INFO_BW_320, RATE_INFO_BW_EHT_RU, RATE_INFO_BW_1, RATE_INFO_BW_2,
                    RATE_INFO_BW_4, RATE_INFO_BW_8, RATE_INFO_BW_16 };
struct rate_info { u16 flags; u16 legacy; u8 mcs; u8 nss; u8 bw; u8 he_gi; u8 he_dcm; u8 he_ru_alloc; u8 n_bonded_ch;
                   u8 eht_gi; u8 eht_ru_alloc; };
u32 cfg80211_calculate_bitrate(struct rate_info* r);
struct sta_bss_parameters { u8 flags, dtim_period; u16 beacon_interval; };
struct station_info {
    u64 filled;
    u32 connected_time, inactive_time;
    u64 assoc_at;
    u64 rx_bytes, tx_bytes;
    s8 signal, signal_avg;
    u8 chains;
    s8 chain_signal[IEEE80211_MAX_CHAINS], chain_signal_avg[IEEE80211_MAX_CHAINS];
    struct rate_info txrate, rxrate;
    u32 rx_packets, tx_packets, tx_retries, tx_failed, rx_dropped_misc;
    struct sta_bss_parameters bss_param;
    s64 t_offset;
    u64 rx_beacon;
    u8 rx_beacon_signal_avg;
    s8 ack_signal, avg_ack_signal;
    u64 tx_duration, rx_duration;
    u8 airtime_weight;
};
struct link_station_info { u64 filled; struct rate_info txrate, rxrate; s8 signal, signal_avg; };
enum survey_info_flags { SURVEY_INFO_NOISE_DBM = BIT(0), SURVEY_INFO_IN_USE = BIT(1), SURVEY_INFO_TIME = BIT(2),
                         SURVEY_INFO_TIME_BUSY = BIT(3), SURVEY_INFO_TIME_EXT_BUSY = BIT(4), SURVEY_INFO_TIME_RX = BIT(5),
                         SURVEY_INFO_TIME_TX = BIT(6), SURVEY_INFO_TIME_SCAN = BIT(7), SURVEY_INFO_TIME_BSS_RX = BIT(8) };
struct survey_info { struct ieee80211_channel* channel; u64 time, time_busy, time_ext_busy, time_rx, time_tx, time_scan, time_bss_rx;
                     u32 filled; s8 noise; };
struct cfg80211_ssid { u8 ssid[IEEE80211_MAX_SSID_LEN]; u8 ssid_len; };
struct cfg80211_match_set { struct cfg80211_ssid ssid; u8 bssid[ETH_ALEN]; s32 rssi_thold; };
struct cfg80211_sched_scan_plan { u32 interval, iterations; };
struct cfg80211_scan_6ghz_params { u32 short_ssid; u32 channel_idx; u8 bssid[ETH_ALEN]; bool unsolicited_probe, short_ssid_valid, psc_no_listen; s8 psd_20; };
struct cfg80211_scan_request {
    struct cfg80211_ssid* ssids;
    int n_ssids;
    u32 n_channels;
    const u8* ie;
    size_t ie_len;
    u16 duration;
    bool duration_mandatory;
    u32 flags;
    u32 rates[NUM_NL80211_BANDS];
    struct wireless_dev* wdev;
    u8 mac_addr[ETH_ALEN] __aligned(2);
    u8 mac_addr_mask[ETH_ALEN] __aligned(2);
    u8 bssid[ETH_ALEN] __aligned(2);
    struct wiphy* wiphy;
    unsigned long scan_start;
    bool no_cck;
    bool scan_6ghz;
    u32 n_6ghz_params;
    struct cfg80211_scan_6ghz_params* scan_6ghz_params;
    s8 tsf_report_link_id;
    struct ieee80211_channel* channels[0];
};
struct cfg80211_scan_info { u64 scan_start_tsf; u8 tsf_bssid[ETH_ALEN] __aligned(2); bool aborted; };
struct cfg80211_sched_scan_request {
    u64 reqid;
    struct cfg80211_ssid* ssids;
    int n_ssids;
    u32 n_channels;
    const u8* ie;
    size_t ie_len;
    u32 flags;
    struct cfg80211_match_set* match_sets;
    int n_match_sets;
    s32 min_rssi_thold;
    u32 delay;
    struct cfg80211_sched_scan_plan* scan_plans;
    int n_scan_plans;
    u8 mac_addr[ETH_ALEN] __aligned(2);
    u8 mac_addr_mask[ETH_ALEN] __aligned(2);
    struct wiphy* wiphy;
    struct ieee80211_channel* channels[0];
};
struct cfg80211_bitrate_mask {
    struct {
        u32 legacy;
        u8 ht_mcs[IEEE80211_HT_MCS_MASK_LEN];
        u16 vht_mcs[8];
        u16 he_mcs[8];
        u16 eht_mcs[8];
        u16 uhr_mcs[8];
        enum nl80211_txrate_gi gi;
        enum nl80211_he_gi he_gi;
        enum nl80211_he_ltf he_ltf;
        enum nl80211_eht_gi eht_gi;
        enum nl80211_eht_ltf eht_ltf;
    } control[NUM_NL80211_BANDS];
};
struct cfg80211_he_bss_color { u8 color; bool enabled, partial; };
struct ieee80211_he_obss_pd { bool enable; u8 sr_ctrl, non_srg_max_offset, min_offset, max_offset; u8 bss_color_bitmap[8];
                              u8 partial_bssid_bitmap[8]; };
struct cfg80211_pkt_pattern { const u8* mask; const u8* pattern; int pattern_len; int pkt_offset; };
struct cfg80211_wowlan_tcp;
struct cfg80211_wowlan {
    bool any, disconnect, magic_pkt, gtk_rekey_failure, eap_identity_req, four_way_handshake, rfkill_release;
    struct cfg80211_pkt_pattern* patterns;
    struct cfg80211_wowlan_tcp* tcp;
    int n_patterns;
    struct cfg80211_sched_scan_request* nd_config;
};
struct cfg80211_wowlan_wakeup;
struct cfg80211_gtk_rekey_data { const u8 *kek, *kck, *replay_ctr; u32 akm; u8 kek_len, kck_len; };
struct wiphy_wowlan_tcp_support;
struct wiphy_wowlan_support { u32 flags; int n_patterns; int pattern_max_len; int pattern_min_len; int max_pkt_offset;
                              int max_nd_match_sets; const struct wiphy_wowlan_tcp_support* tcp; };
enum wiphy_wowlan_support_flags { WIPHY_WOWLAN_ANY = BIT(0), WIPHY_WOWLAN_MAGIC_PKT = BIT(1), WIPHY_WOWLAN_DISCONNECT = BIT(2),
                                  WIPHY_WOWLAN_SUPPORTS_GTK_REKEY = BIT(3), WIPHY_WOWLAN_GTK_REKEY_FAILURE = BIT(4),
                                  WIPHY_WOWLAN_EAP_IDENTITY_REQ = BIT(5), WIPHY_WOWLAN_4WAY_HANDSHAKE = BIT(6),
                                  WIPHY_WOWLAN_RFKILL_RELEASE = BIT(7), WIPHY_WOWLAN_NET_DETECT = BIT(8) };
struct cfg80211_sar_freq_ranges { u32 start_freq, end_freq; };
struct cfg80211_sar_capa { enum nl80211_sar_type type; u32 num_freq_ranges; const struct cfg80211_sar_freq_ranges* freq_ranges; };
struct cfg80211_sar_sub_specs { s32 power; u32 freq_range_index; };
struct cfg80211_sar_specs { enum nl80211_sar_type type; u32 num_sub_specs; struct cfg80211_sar_sub_specs sub_specs[0]; };
struct cfg80211_tid_cfg { bool config_override; u8 tids; u64 mask; enum nl80211_tid_config noack; u8 retry_long, retry_short;
                          enum nl80211_tid_config ampdu, rtscts, amsdu; enum nl80211_tx_rate_setting txrate_type;
                          struct cfg80211_bitrate_mask txrate_mask; };
struct cfg80211_tid_config { const u8* peer; u32 n_tid_conf; struct cfg80211_tid_cfg tid_conf[0]; };
struct cfg80211_set_hw_timestamp { const u8* macaddr; bool enable; };
struct cfg80211_ftm_responder_stats;
struct cfg80211_pmsr_request;
struct cfg80211_nan_func;
struct cfg80211_nan_match_params;
struct cfg80211_nan_band_config { struct ieee80211_channel* chan; s8 rssi_close, rssi_middle; u8 awake_dw_interval; bool disable_scan; };
struct cfg80211_nan_conf {
    u8 master_pref;
    u8 bands;
    const u8* cluster_id;
    u16 scan_period;
    u16 scan_dwell_time;
    u8 discovery_beacon_interval;
    bool enable_dw_notification;
    struct cfg80211_nan_band_config band_cfgs[NUM_NL80211_BANDS];
    const u8* extra_nan_attrs;
    u16 extra_nan_attrs_len;
    const u8* vendor_elems;
    u16 vendor_elems_len;
};
#define CFG80211_NAN_SCHED_NUM_TIME_SLOTS 32
#define CFG80211_NAN_MAX_PEER_MAPS 2
#define CFG80211_NAN_CONF_CHANGED_PREF BIT(0)
#define CFG80211_NAN_CONF_CHANGED_BANDS BIT(1)
#define CFG80211_NAN_CONF_CHANGED_CONFIG BIT(2)
struct wiphy_nan_capa { u32 flags; u8 op_mode; u8 n_antennas; u16 max_channel_switch_time; u8 dev_capabilities;
                        struct { struct ieee80211_sta_ht_cap ht; struct ieee80211_sta_vht_cap vht; struct ieee80211_sta_he_cap he; } phy; };
#define CFG80211_NAN_INVALID_MAP_ID 0xff
#define WIPHY_NAN_FLAGS_CONFIGURABLE_SYNC BIT(0)
#define WIPHY_NAN_FLAGS_USERSPACE_DE BIT(1)
#define NAN_OP_MODE_PHY_MODE_VHT BIT(0)
#define NAN_OP_MODE_PHY_MODE_HE BIT(1)
#define NAN_OP_MODE_PHY_MODE_MASK 0x03
#define NAN_DEV_CAPA_EXT_KEY_ID_SUPPORTED BIT(0)
void cfg80211_next_nan_dw_notif(struct wireless_dev* wdev, struct ieee80211_channel* chan, gfp_t gfp);
void cfg80211_nan_ulw_update(struct wireless_dev* wdev, const u8* ulw, size_t ulw_len, gfp_t gfp);
struct wiphy_iftype_ext_capab { enum nl80211_iftype iftype; const u8* extended_capabilities; const u8* extended_capabilities_mask;
                                u8 extended_capabilities_len; u16 eml_capabilities; u16 mld_capa_and_ops; };
const struct wiphy_iftype_ext_capab* cfg80211_get_iftype_ext_capa(struct wiphy* w, enum nl80211_iftype t);
struct ieee80211_iface_limit { u16 max; u16 types; };
struct ieee80211_iface_combination { const struct ieee80211_iface_limit* limits; u32 num_different_channels; u16 max_interfaces;
                                     u8 n_limits; bool beacon_int_infra_match; u8 radar_detect_widths; u8 radar_detect_regions;
                                     u32 beacon_int_min_gcd; };
struct ieee80211_txrx_stypes { u16 tx, rx; };
struct mac_address;
enum environment_cap { ENVIRON_ANY, ENVIRON_INDOOR, ENVIRON_OUTDOOR };
struct regulatory_request { int wiphy_idx; enum nl80211_reg_initiator initiator; enum nl80211_user_reg_hint_type user_reg_hint_type;
                            char alpha2[3]; enum nl80211_dfs_regions dfs_region; bool intersect; bool processed;
                            enum environment_cap country_ie_env; struct list_head list; };
enum ieee80211_regulatory_flags { REGULATORY_CUSTOM_REG = BIT(0), REGULATORY_STRICT_REG = BIT(1),
                                  REGULATORY_DISABLE_BEACON_HINTS = BIT(2), REGULATORY_COUNTRY_IE_FOLLOW_POWER = BIT(3),
                                  REGULATORY_COUNTRY_IE_IGNORE = BIT(4), REGULATORY_ENABLE_RELAX_NO_IR = BIT(5),
                                  REGULATORY_WIPHY_SELF_MANAGED = BIT(7) };
struct ieee80211_freq_range { u32 start_freq_khz, end_freq_khz, max_bandwidth_khz; };
struct ieee80211_power_rule { u32 max_antenna_gain, max_eirp; };
struct ieee80211_wmm_ac { u16 cw_min, cw_max, cot; u8 aifsn; };
struct ieee80211_wmm_rule { struct ieee80211_wmm_ac client[IEEE80211_NUM_ACS], ap[IEEE80211_NUM_ACS]; };
struct ieee80211_reg_rule { struct ieee80211_freq_range freq_range; struct ieee80211_power_rule power_rule;
                            struct ieee80211_wmm_rule wmm_rule; u32 flags; u32 dfs_cac_ms; bool has_wmm; s8 psd; };
struct ieee80211_regdomain { struct rcu_head rcu_head; u32 n_reg_rules; char alpha2[3]; enum nl80211_dfs_regions dfs_region;
                             struct ieee80211_reg_rule reg_rules[]; };
#define MHZ_TO_KHZ(f) ((f) * 1000)
#define KHZ_TO_MHZ(f) ((f) / 1000)
#define DBI_TO_MBI(g) ((g) * 100)
#define MBI_TO_DBI(g) ((g) / 100)
#define DBM_TO_MBM(g) ((g) * 100)
#define MBM_TO_DBM(g) ((g) / 100)
#define REG_RULE_EXT(start, end, bw, gain, eirp, dfs_cac, reg_flags)                                                \
    { .freq_range.start_freq_khz = MHZ_TO_KHZ(start), .freq_range.end_freq_khz = MHZ_TO_KHZ(end),                  \
      .freq_range.max_bandwidth_khz = MHZ_TO_KHZ(bw), .power_rule.max_antenna_gain = DBI_TO_MBI(gain),             \
      .power_rule.max_eirp = DBM_TO_MBM(eirp), .flags = reg_flags, .dfs_cac_ms = dfs_cac }
#define REG_RULE(start, end, bw, gain, eirp, reg_flags) REG_RULE_EXT(start, end, bw, gain, eirp, 0, reg_flags)
const struct ieee80211_reg_rule* freq_reg_info(struct wiphy* w, u32 center_freq);
int regulatory_hint(struct wiphy* w, const char* alpha2);
int regulatory_set_wiphy_regd(struct wiphy* w, struct ieee80211_regdomain* rd);
#define regulatory_set_wiphy_regd_sync(w, rd) regulatory_set_wiphy_regd(w, rd)
void wiphy_apply_custom_regulatory(struct wiphy* w, const struct ieee80211_regdomain* rd);
#define reg_initiator_name(i) "regd"
enum wiphy_flags {
    WIPHY_FLAG_SUPPORTS_MLO = BIT(1), WIPHY_FLAG_SPLIT_SCAN_6GHZ = BIT(2), WIPHY_FLAG_NETNS_OK = BIT(3),
    WIPHY_FLAG_PS_ON_BY_DEFAULT = BIT(4), WIPHY_FLAG_4ADDR_AP = BIT(5), WIPHY_FLAG_4ADDR_STATION = BIT(6),
    WIPHY_FLAG_CONTROL_PORT_PROTOCOL = BIT(7), WIPHY_FLAG_IBSS_RSN = BIT(8), WIPHY_FLAG_DISABLE_WEXT = BIT(9),
    WIPHY_FLAG_MESH_AUTH = BIT(10), WIPHY_FLAG_SUPPORTS_EXT_KCK_32 = BIT(11), WIPHY_FLAG_SUPPORTS_NSTR_NONPRIMARY = BIT(12),
    WIPHY_FLAG_SUPPORTS_FW_ROAM = BIT(13), WIPHY_FLAG_AP_UAPSD = BIT(14), WIPHY_FLAG_SUPPORTS_TDLS = BIT(15),
    WIPHY_FLAG_TDLS_EXTERNAL_SETUP = BIT(16), WIPHY_FLAG_HAVE_AP_SME = BIT(17), WIPHY_FLAG_REPORTS_OBSS = BIT(18),
    WIPHY_FLAG_AP_PROBE_RESP_OFFLOAD = BIT(19), WIPHY_FLAG_OFFCHAN_TX = BIT(20), WIPHY_FLAG_HAS_REMAIN_ON_CHANNEL = BIT(21),
    WIPHY_FLAG_SUPPORTS_5_10_MHZ = BIT(22), WIPHY_FLAG_HAS_CHANNEL_SWITCH = BIT(23), WIPHY_FLAG_NOTIFY_REGDOM_BY_DRIVER = BIT(24),
    WIPHY_FLAG_CHANNEL_CHANGE_ON_BEACON = BIT(25)
};
#define NL80211_EXT_FEATURE_BITS_K 160
struct wireless_dev { struct wiphy* wiphy; enum nl80211_iftype iftype; struct net_device* netdev; u8 address[ETH_ALEN] __aligned(2); };
struct wiphy_radio_freq_range { u32 start_freq, end_freq; };
struct wiphy_radio { const struct wiphy_radio_freq_range* freq_range; int n_freq_range;
                     const struct ieee80211_iface_combination* iface_combinations; int n_iface_combinations; u32 antenna_mask; };
struct wiphy_vendor_command;
struct wiphy {
    struct mutex mtx;
    u8 perm_addr[ETH_ALEN];
    u8 addr_mask[ETH_ALEN];
    struct mac_address* addresses;
    const struct ieee80211_txrx_stypes* mgmt_stypes;
    const struct ieee80211_iface_combination* iface_combinations;
    int n_iface_combinations;
    u16 software_iftypes;
    u16 n_addresses;
    u16 interface_modes;
    u16 max_acl_mac_addrs;
    u32 flags, regulatory_flags, features;
    u8 ext_features[DIV_ROUND_UP(NL80211_EXT_FEATURE_BITS_K, 8)];
    u32 ap_sme_capa;
    int bss_select_support;
    u8 max_scan_ssids, max_sched_scan_reqs, max_sched_scan_ssids, max_match_sets;
    u16 max_scan_ie_len, max_sched_scan_ie_len;
    u32 max_sched_scan_plans, max_sched_scan_plan_interval, max_sched_scan_plan_iterations;
    int n_cipher_suites;
    const u32* cipher_suites;
    int n_akm_suites;
    const u32* akm_suites;
    u8 retry_short, retry_long;
    u32 frag_threshold, rts_threshold;
    u8 coverage_class;
    char fw_version[32];
    u32 hw_version;
    const struct wiphy_wowlan_support* wowlan;
    struct cfg80211_wowlan* wowlan_config;
    u16 max_remain_on_channel_duration;
    u8 max_num_pmkids;
    u32 available_antennas_tx, available_antennas_rx;
    u32 probe_resp_offload;
    const u8 *extended_capabilities, *extended_capabilities_mask;
    u8 extended_capabilities_len;
    const struct wiphy_iftype_ext_capab* iftype_ext_capab;
    unsigned int num_iftype_ext_capab;
    const void* privid;
    struct ieee80211_supported_band* bands[NUM_NL80211_BANDS];
    void (*reg_notifier)(struct wiphy* w, struct regulatory_request* r);
    const struct ieee80211_regdomain* regd;
    struct device dev;
    bool registered;
    struct dentry* debugfsdir;
    const struct ieee80211_ht_cap* ht_capa_mod_mask;
    const struct ieee80211_vht_cap* vht_capa_mod_mask;
    struct list_head wdev_list;
    const struct wiphy_vendor_command* vendor_commands;
    const struct nl80211_vendor_cmd_info* vendor_events;
    int n_vendor_commands, n_vendor_events;
    u16 max_ap_assoc_sta;
    u8 max_num_csa_counters;
    u32 bss_param_support;
    u8 support_mbssid : 1, support_only_he_mbssid : 1;
    const struct cfg80211_pmsr_capabilities* pmsr_capa;
    struct { u64 peer, vif; u8 max_retry; } tid_config_support;
    u8 max_data_retry_count;
    const struct cfg80211_sar_capa* sar_capa;
    u8 mbssid_max_interfaces;
    u8 ema_max_profile_periodicity;
    u16 max_num_akm_suites;
    u16 hw_timestamp_max_peers;
    int n_radio;
    const struct wiphy_radio* radio;
    u8 nan_supported_bands;
    struct wiphy_nan_capa nan_capa;
    char priv[0] __aligned(32);
};
#define wiphy_priv(w) ((void*)(w)->priv)
#define wiphy_dev(w) ((w)->dev.parent)
#define set_wiphy_dev(w, d) ((w)->dev.parent = (d))
#define wiphy_name(w) "mt76"
#define wiphy_lock(w) mt76k_mutex_lock(&(w)->mtx)
#define wiphy_unlock(w) mt76k_mutex_unlock(&(w)->mtx)
#define wiphy_read_of_freq_limits(w) ((void)0)
#define wiphy_rfkill_set_hw_state(w, b) ((void)0)
#define wiphy_rfkill_start_polling(w) ((void)0)
#define wiphy_rfkill_stop_polling(w) ((void)0)
static inline void wiphy_ext_feature_set(struct wiphy* w, int f) { w->ext_features[f / 8] |= (u8)BIT(f % 8); }
static inline bool wiphy_ext_feature_isset(struct wiphy* w, int f) { return (w->ext_features[f / 8] & BIT(f % 8)) != 0; }
struct wiphy_work;
typedef void (*wiphy_work_func_t)(struct wiphy* w, struct wiphy_work* wk);
struct wiphy_work { struct work_struct w; wiphy_work_func_t func; struct wiphy* wiphy; };
struct wiphy_delayed_work { struct wiphy_work work; };
void mt76k_wiphy_work_fire(struct work_struct* w);
#define wiphy_work_init(wk, f) (INIT_WORK(&(wk)->w, mt76k_wiphy_work_fire), (wk)->func = (f))
#define wiphy_work_queue(wi, wk) ((wk)->wiphy = (wi), mt76k_queue_work(&(wk)->w, 0, 0))
#define wiphy_work_cancel(wi, wk) mt76k_cancel_work(&(wk)->w)
#define wiphy_delayed_work_init(dw, f) wiphy_work_init(&(dw)->work, f)
#define wiphy_delayed_work_queue(wi, dw, d) ((dw)->work.wiphy = (wi), mt76k_queue_work(&(dw)->work.w, d, 1))
#define wiphy_delayed_work_cancel(wi, dw) mt76k_cancel_work(&(dw)->work.w)
#define wiphy_delayed_work_pending(wi, dw) ((dw)->work.w.pending)
struct cfg80211_bss;
struct cfg80211_pmsr_capabilities;
struct cfg80211_ftm_responder_stats;
struct vif_params;
/* vendor and test-mode commands: none */
struct wiphy_vendor_command { struct nl80211_vendor_cmd_info info; u32 flags; void* doit; void* dumpit; const struct nla_policy* policy; int maxattr; };
#define WIPHY_VENDOR_CMD_NEED_WDEV BIT(0)
#define WIPHY_VENDOR_CMD_NEED_NETDEV BIT(1)
#define WIPHY_VENDOR_CMD_NEED_RUNNING BIT(2)
#define VENDOR_CMD_RAW_DATA ((const struct nla_policy*)(long)(-ENODATA))
#define cfg80211_testmode_alloc_reply_skb(w, n) mt76k_alloc_skb(n)
#define cfg80211_testmode_reply(skb) (kfree_skb(skb), 0)
#define cfg80211_vendor_cmd_alloc_reply_skb(w, n) mt76k_alloc_skb(n)
#define cfg80211_vendor_cmd_reply(skb) (kfree_skb(skb), 0)
#define cfg80211_vendor_event_alloc(w, wd, n, i, g) mt76k_alloc_skb(n)
#define cfg80211_vendor_event(skb, g) kfree_skb(skb)
#define nla_put(skb, t, n, d) 0
#define nla_put_u8(skb, t, v) 0
#define nla_put_u16(skb, t, v) 0
#define nla_put_u32(skb, t, v) 0
#define nla_put_s32(skb, t, v) 0
#define nla_put_u64_64bit(skb, t, v, p) 0
#define nla_nest_start(skb, t) ((struct nlattr*)0)
#define nla_nest_start_noflag(skb, t) ((struct nlattr*)0)
#define nla_nest_end(skb, n) 0
#define nla_nest_cancel(skb, n) ((void)0)
#define nla_parse_deprecated(tb, max, h, l, p, e) (-EINVAL)
#define nla_parse_nested_deprecated(tb, max, n, p, e) (-EINVAL)
#define nla_get_u8(n) ((u8)0)
#define nla_get_u16(n) ((u16)0)
#define nla_get_u32(n) ((u32)0)
#define nla_get_s32(n) ((s32)0)
#define nla_get_u64(n) ((u64)0)
#define nla_data(n) ((void*)((n) + 1))
#define nla_len(n) 0
#define nla_type(n) 0
#define nla_for_each_nested(pos, nla, rem) for ((pos) = 0, (rem) = 0; pos; )
#define NLA_U8 1
#define NLA_U16 2
#define NLA_U32 3
#define NLA_U64 4
#define NLA_S8 6
#define NLA_S16 7
#define NLA_S32 8
#define NLA_NESTED 9
#define NLA_STRING 10
#define NLA_BINARY 11
#define NLA_FLAG 12
#define NLA_POLICY_NESTED(p) { NLA_NESTED, 0 }
#define NLA_POLICY_EXACT_LEN(n) { NLA_BINARY, n }
#define NLA_POLICY_MAX(t, m) { t, 0 }
#define NLA_POLICY_RANGE(t, a, b) { t, 0 }
#define NL80211_TESTMODE_K 0
#define CFG80211_TESTMODE_CMD(cmd)
#define CFG80211_TESTMODE_DUMP(cmd)

/* ==== BEGIN mac80211.h (generated) ==== */
#ifndef MAC80211_H
#define MAC80211_H
struct device;
enum ieee80211_max_queues {
	IEEE80211_MAX_QUEUES =		16,
	IEEE80211_MAX_QUEUE_MAP =	BIT(IEEE80211_MAX_QUEUES) - 1,
};
#define IEEE80211_INVAL_HW_QUEUE	0xff
enum ieee80211_ac_numbers {
	IEEE80211_AC_VO		= 0,
	IEEE80211_AC_VI		= 1,
	IEEE80211_AC_BE		= 2,
	IEEE80211_AC_BK		= 3,
};
struct ieee80211_tx_queue_params {
	u16 txop;
	u16 cw_min;
	u16 cw_max;
	u8 aifs;
	bool acm;
	bool uapsd;
	bool mu_edca;
	struct ieee80211_he_mu_edca_param_ac_rec mu_edca_param_rec;
};
struct ieee80211_low_level_stats {
	unsigned int dot11ACKFailureCount;
	unsigned int dot11RTSFailureCount;
	unsigned int dot11FCSErrorCount;
	unsigned int dot11RTSSuccessCount;
};
enum ieee80211_chanctx_change {
	IEEE80211_CHANCTX_CHANGE_WIDTH		= BIT(0),
	IEEE80211_CHANCTX_CHANGE_RX_CHAINS	= BIT(1),
	IEEE80211_CHANCTX_CHANGE_RADAR		= BIT(2),
	IEEE80211_CHANCTX_CHANGE_CHANNEL	= BIT(3),
	IEEE80211_CHANCTX_CHANGE_MIN_DEF	= BIT(4),
	IEEE80211_CHANCTX_CHANGE_AP		= BIT(5),
	IEEE80211_CHANCTX_CHANGE_PUNCTURING	= BIT(6),
	IEEE80211_CHANCTX_CHANGE_NPCA		= BIT(7),
	IEEE80211_CHANCTX_CHANGE_NPCA_PUNCT	= BIT(8),
};
struct ieee80211_chan_req {
	struct cfg80211_chan_def oper;
	struct cfg80211_chan_def ap;
	bool require_npca;
};
struct ieee80211_chanctx_conf {
	struct cfg80211_chan_def def;
	struct cfg80211_chan_def min_def;
	struct cfg80211_chan_def ap;
	int radio_idx;
	u8 rx_chains_static, rx_chains_dynamic;
	bool radar_enabled;
	u8 drv_priv[] __aligned(sizeof(void *));
};
enum ieee80211_chanctx_switch_mode {
	CHANCTX_SWMODE_REASSIGN_VIF,
	CHANCTX_SWMODE_SWAP_CONTEXTS,
};
struct ieee80211_vif_chanctx_switch {
	struct ieee80211_vif *vif;
	struct ieee80211_bss_conf *link_conf;
	struct ieee80211_chanctx_conf *old_ctx;
	struct ieee80211_chanctx_conf *new_ctx;
};
enum ieee80211_bss_change {
	BSS_CHANGED_ASSOC		= 1<<0,
	BSS_CHANGED_ERP_CTS_PROT	= 1<<1,
	BSS_CHANGED_ERP_PREAMBLE	= 1<<2,
	BSS_CHANGED_ERP_SLOT		= 1<<3,
	BSS_CHANGED_HT			= 1<<4,
	BSS_CHANGED_BASIC_RATES		= 1<<5,
	BSS_CHANGED_BEACON_INT		= 1<<6,
	BSS_CHANGED_BSSID		= 1<<7,
	BSS_CHANGED_BEACON		= 1<<8,
	BSS_CHANGED_BEACON_ENABLED	= 1<<9,
	BSS_CHANGED_CQM			= 1<<10,
	BSS_CHANGED_IBSS		= 1<<11,
	BSS_CHANGED_ARP_FILTER		= 1<<12,
	BSS_CHANGED_QOS			= 1<<13,
	BSS_CHANGED_IDLE		= 1<<14,
	BSS_CHANGED_SSID		= 1<<15,
	BSS_CHANGED_AP_PROBE_RESP	= 1<<16,
	BSS_CHANGED_PS			= 1<<17,
	BSS_CHANGED_TXPOWER		= 1<<18,
	BSS_CHANGED_P2P_PS		= 1<<19,
	BSS_CHANGED_BEACON_INFO		= 1<<20,
	BSS_CHANGED_BANDWIDTH		= 1<<21,
	BSS_CHANGED_OCB                 = 1<<22,
	BSS_CHANGED_MU_GROUPS		= 1<<23,
	BSS_CHANGED_KEEP_ALIVE		= 1<<24,
	BSS_CHANGED_MCAST_RATE		= 1<<25,
	BSS_CHANGED_FTM_RESPONDER	= 1<<26,
	BSS_CHANGED_TWT			= 1<<27,
	BSS_CHANGED_HE_OBSS_PD		= 1<<28,
	BSS_CHANGED_HE_BSS_COLOR	= 1<<29,
	BSS_CHANGED_FILS_DISCOVERY      = 1<<30,
	BSS_CHANGED_UNSOL_BCAST_PROBE_RESP = BIT_ULL(31),
	BSS_CHANGED_MLD_VALID_LINKS	= BIT_ULL(33),
	BSS_CHANGED_MLD_TTLM		= BIT_ULL(34),
	BSS_CHANGED_TPE			= BIT_ULL(35),
	BSS_CHANGED_NAN_LOCAL_SCHED	= BIT_ULL(36),
	BSS_CHANGED_NPCA		= BIT_ULL(37),
};
#define IEEE80211_BSS_ARP_ADDR_LIST_LEN 4
enum ieee80211_event_type {
	RSSI_EVENT,
	MLME_EVENT,
	BAR_RX_EVENT,
	BA_FRAME_TIMEOUT,
};
enum ieee80211_rssi_event_data {
	RSSI_EVENT_HIGH,
	RSSI_EVENT_LOW,
};
struct ieee80211_rssi_event {
	enum ieee80211_rssi_event_data data;
};
enum ieee80211_mlme_event_data {
	AUTH_EVENT,
	ASSOC_EVENT,
	DEAUTH_RX_EVENT,
	DEAUTH_TX_EVENT,
};
enum ieee80211_mlme_event_status {
	MLME_SUCCESS,
	MLME_DENIED,
	MLME_TIMEOUT,
};
struct ieee80211_mlme_event {
	enum ieee80211_mlme_event_data data;
	enum ieee80211_mlme_event_status status;
	u16 reason;
};
struct ieee80211_ba_event {
	struct ieee80211_sta *sta;
	u16 tid;
	u16 ssn;
};
struct ieee80211_event {
	enum ieee80211_event_type type;
	union {
		struct ieee80211_rssi_event rssi;
		struct ieee80211_mlme_event mlme;
		struct ieee80211_ba_event ba;
	} u;
};
struct ieee80211_mu_group_data {
	u8 membership[WLAN_MEMBERSHIP_LEN];
	u8 position[WLAN_USER_POSITION_LEN];
};
struct ieee80211_ftm_responder_params {
	const u8 *lci;
	const u8 *civicloc;
	size_t lci_len;
	size_t civicloc_len;
};
struct ieee80211_fils_discovery {
	u32 min_interval;
	u32 max_interval;
};
#define IEEE80211_TPE_EIRP_ENTRIES_320MHZ	5
struct ieee80211_parsed_tpe_eirp {
	bool valid;
	s8 power[IEEE80211_TPE_EIRP_ENTRIES_320MHZ];
	u8 count;
};
#define IEEE80211_TPE_PSD_ENTRIES_320MHZ	16
struct ieee80211_parsed_tpe_psd {
	bool valid;
	s8 power[IEEE80211_TPE_PSD_ENTRIES_320MHZ];
	u8 count, n;
};
struct ieee80211_parsed_tpe {
	struct ieee80211_parsed_tpe_eirp max_local[2], max_reg_client[2];
	struct ieee80211_parsed_tpe_psd psd_local[2], psd_reg_client[2];
};
struct ieee80211_bss_npca_params {
	u32 min_dur_thresh:4,
	    switch_delay:6,
	    switch_back_delay:6,
	    init_qsrc:2,
	    moplen:1,
	    enabled:1;
};
struct ieee80211_bss_conf {
	struct ieee80211_vif *vif;
	struct cfg80211_bss *bss;
	const u8 *bssid;
	unsigned int link_id;
	u8 addr[ETH_ALEN] __aligned(2);
	u8 htc_trig_based_pkt_ext;
	bool uora_exists;
	u8 uora_ocw_range;
	u16 frame_time_rts_th;
	bool he_support;
	bool twt_requester;
	bool twt_responder;
	bool twt_broadcast;
	bool use_cts_prot;
	bool use_short_preamble;
	bool use_short_slot;
	bool enable_beacon;
	u8 dtim_period;
	u16 beacon_int;
	u16 assoc_capability;
	u64 sync_tsf;
	u32 sync_device_ts;
	u8 sync_dtim_count;
	u32 basic_rates;
	struct ieee80211_rate *beacon_rate;
	int mcast_rate[NUM_NL80211_BANDS];
	u16 ht_operation_mode;
	s32 cqm_rssi_thold;
	u32 cqm_rssi_hyst;
	s32 cqm_rssi_low;
	s32 cqm_rssi_high;
	struct ieee80211_chan_req chanreq;
	struct ieee80211_mu_group_data mu_group;
	bool qos;
	bool hidden_ssid;
	int txpower;
	enum nl80211_tx_power_setting txpower_type;
	struct ieee80211_p2p_noa_attr p2p_noa_attr;
	bool allow_p2p_go_ps;
	u16 max_idle_period;
	bool protected_keep_alive;
	bool ftm_responder;
	struct ieee80211_ftm_responder_params *ftmr_params;
	bool nontransmitted;
	struct ieee80211_bss_conf __rcu *tx_bss_conf;
	u8 transmitter_bssid[ETH_ALEN];
	u8 bssid_index;
	u8 bssid_indicator;
	bool ema_ap;
	u8 profile_periodicity;
	struct {
		u32 params;
		u16 nss_set;
	} he_oper;
	struct ieee80211_he_obss_pd he_obss_pd;
	struct cfg80211_he_bss_color he_bss_color;
	struct ieee80211_fils_discovery fils_discovery;
	u32 unsol_bcast_probe_resp_interval;
	struct cfg80211_bitrate_mask beacon_tx_rate;
	enum ieee80211_ap_reg_power power_type;
	struct ieee80211_parsed_tpe tpe;
	u8 pwr_reduction;
	bool eht_support;
	bool epcs_support;
	bool uhr_support;
	bool csa_active;
	bool mu_mimo_owner;
	struct ieee80211_chanctx_conf __rcu *chanctx_conf;
	bool color_change_active;
	u8 color_change_color;
	bool ht_ldpc;
	bool vht_ldpc;
	bool he_ldpc;
	bool vht_su_beamformer;
	bool vht_su_beamformee;
	bool vht_mu_beamformer;
	bool vht_mu_beamformee;
	bool he_su_beamformer;
	bool he_su_beamformee;
	bool he_mu_beamformer;
	bool he_full_ul_mumimo;
	bool eht_su_beamformer;
	bool eht_su_beamformee;
	bool eht_mu_beamformer;
	bool eht_80mhz_full_bw_ul_mumimo;
	bool eht_disable_mcs15;
	u8 bss_param_ch_cnt;
	u8 bss_param_ch_cnt_link_id;
	u8 enh_bss_param_ch_cnt;
	u8 enh_bss_param_ch_cnt_link_id;
	u8 s1g_long_beacon_period;
	struct ieee80211_bss_npca_params npca;
};
#define IEEE80211_NAN_MAX_CHANNELS 3
struct ieee80211_nan_channel {
	struct ieee80211_chan_req chanreq;
	u8 needed_rx_chains;
	struct ieee80211_chanctx_conf *chanctx_conf;
	u8 channel_entry[6];
	bool no_evacuate;
};
struct ieee80211_nan_peer_map {
	u8 map_id;
	struct ieee80211_nan_channel *slots[CFG80211_NAN_SCHED_NUM_TIME_SLOTS];
};
struct ieee80211_nan_peer_sched {
	u8 seq_id;
	u16 committed_dw;
	u16 max_chan_switch;
	const u8 *init_ulw;
	u16 ulw_size;
	struct ieee80211_nan_peer_map maps[CFG80211_NAN_MAX_PEER_MAPS];
	u8 n_channels;
	struct ieee80211_nan_channel channels[] __counted_by(n_channels);
};
enum mac80211_tx_info_flags {
	IEEE80211_TX_CTL_REQ_TX_STATUS		= BIT(0),
	IEEE80211_TX_CTL_ASSIGN_SEQ		= BIT(1),
	IEEE80211_TX_CTL_NO_ACK			= BIT(2),
	IEEE80211_TX_CTL_CLEAR_PS_FILT		= BIT(3),
	IEEE80211_TX_CTL_FIRST_FRAGMENT		= BIT(4),
	IEEE80211_TX_CTL_SEND_AFTER_DTIM	= BIT(5),
	IEEE80211_TX_CTL_AMPDU			= BIT(6),
	IEEE80211_TX_CTL_INJECTED		= BIT(7),
	IEEE80211_TX_STAT_TX_FILTERED		= BIT(8),
	IEEE80211_TX_STAT_ACK			= BIT(9),
	IEEE80211_TX_STAT_AMPDU			= BIT(10),
	IEEE80211_TX_STAT_AMPDU_NO_BACK		= BIT(11),
	IEEE80211_TX_CTL_RATE_CTRL_PROBE	= BIT(12),
	IEEE80211_TX_INTFL_OFFCHAN_TX_OK	= BIT(13),
	IEEE80211_TX_CTL_HW_80211_ENCAP		= BIT(14),
	IEEE80211_TX_INTFL_RETRIED		= BIT(15),
	IEEE80211_TX_INTFL_DONT_ENCRYPT		= BIT(16),
	IEEE80211_TX_CTL_NO_PS_BUFFER		= BIT(17),
	IEEE80211_TX_CTL_MORE_FRAMES		= BIT(18),
	IEEE80211_TX_INTFL_RETRANSMISSION	= BIT(19),
	IEEE80211_TX_INTFL_MLME_CONN_TX		= BIT(20),
	IEEE80211_TX_INTFL_NL80211_FRAME_TX	= BIT(21),
	IEEE80211_TX_CTL_LDPC			= BIT(22),
	IEEE80211_TX_CTL_STBC			= BIT(23) | BIT(24),
	IEEE80211_TX_CTL_TX_OFFCHAN		= BIT(25),
	IEEE80211_TX_INTFL_TKIP_MIC_FAILURE	= BIT(26),
	IEEE80211_TX_CTL_NO_CCK_RATE		= BIT(27),
	IEEE80211_TX_STATUS_EOSP		= BIT(28),
	IEEE80211_TX_CTL_USE_MINRATE		= BIT(29),
	IEEE80211_TX_CTL_DONTFRAG		= BIT(30),
	IEEE80211_TX_STAT_NOACK_TRANSMITTED	= BIT(31),
};
#define IEEE80211_TX_CTL_STBC_SHIFT		23
#define IEEE80211_TX_RC_S1G_MCS IEEE80211_TX_RC_VHT_MCS
enum mac80211_tx_control_flags {
	IEEE80211_TX_CTRL_PORT_CTRL_PROTO	= BIT(0),
	IEEE80211_TX_CTRL_PS_RESPONSE		= BIT(1),
	IEEE80211_TX_CTRL_RATE_INJECT		= BIT(2),
	IEEE80211_TX_CTRL_AMSDU			= BIT(3),
	IEEE80211_TX_CTRL_FAST_XMIT		= BIT(4),
	IEEE80211_TX_CTRL_SKIP_MPATH_LOOKUP	= BIT(5),
	IEEE80211_TX_INTCFL_NEED_TXPROCESSING	= BIT(6),
	IEEE80211_TX_CTRL_NO_SEQNO		= BIT(7),
	IEEE80211_TX_CTRL_DONT_REORDER		= BIT(8),
	IEEE80211_TX_CTRL_MCAST_MLO_FIRST_TX	= BIT(9),
	IEEE80211_TX_CTRL_DONT_USE_RATE_MASK	= BIT(10),
	IEEE80211_TX_CTRL_MLO_LINK		= 0xf0000000,
};
#define IEEE80211_LINK_UNSPECIFIED	0xf
#define IEEE80211_TX_CTRL_MLO_LINK_UNSPEC	\
	u32_encode_bits(IEEE80211_LINK_UNSPECIFIED, \
			IEEE80211_TX_CTRL_MLO_LINK)
enum mac80211_tx_status_flags {
	IEEE80211_TX_STATUS_ACK_SIGNAL_VALID = BIT(0),
};
#define IEEE80211_TX_TEMPORARY_FLAGS (IEEE80211_TX_CTL_NO_ACK |		      \
	IEEE80211_TX_CTL_CLEAR_PS_FILT | IEEE80211_TX_CTL_FIRST_FRAGMENT |    \
	IEEE80211_TX_CTL_SEND_AFTER_DTIM | IEEE80211_TX_CTL_AMPDU |	      \
	IEEE80211_TX_STAT_TX_FILTERED |	IEEE80211_TX_STAT_ACK |		      \
	IEEE80211_TX_STAT_AMPDU | IEEE80211_TX_STAT_AMPDU_NO_BACK |	      \
	IEEE80211_TX_CTL_RATE_CTRL_PROBE | IEEE80211_TX_CTL_NO_PS_BUFFER |    \
	IEEE80211_TX_CTL_MORE_FRAMES | IEEE80211_TX_CTL_LDPC |		      \
	IEEE80211_TX_CTL_STBC | IEEE80211_TX_STATUS_EOSP)
enum mac80211_rate_control_flags {
	IEEE80211_TX_RC_USE_RTS_CTS		= BIT(0),
	IEEE80211_TX_RC_USE_CTS_PROTECT		= BIT(1),
	IEEE80211_TX_RC_USE_SHORT_PREAMBLE	= BIT(2),
	IEEE80211_TX_RC_MCS			= BIT(3),
	IEEE80211_TX_RC_GREEN_FIELD		= BIT(4),
	IEEE80211_TX_RC_40_MHZ_WIDTH		= BIT(5),
	IEEE80211_TX_RC_DUP_DATA		= BIT(6),
	IEEE80211_TX_RC_SHORT_GI		= BIT(7),
	IEEE80211_TX_RC_VHT_MCS			= BIT(8),
	IEEE80211_TX_RC_80_MHZ_WIDTH		= BIT(9),
	IEEE80211_TX_RC_160_MHZ_WIDTH		= BIT(10),
};
#define IEEE80211_TX_INFO_DRIVER_DATA_SIZE 40
#define IEEE80211_TX_INFO_RATE_DRIVER_DATA_SIZE 24
#define IEEE80211_TX_MAX_RATES	4
#define IEEE80211_TX_RATE_TABLE_SIZE	4
struct ieee80211_tx_rate {
	s8 idx;
	u16 count:5,
	    flags:11;
} __packed;
#define IEEE80211_MAX_TX_RETRY		31
static inline void ieee80211_rate_set_vht(struct ieee80211_tx_rate *rate,
					  u8 mcs, u8 nss)
{
	WARN_ON(mcs & ~0xF);
	WARN_ON((nss - 1) & ~0x7);
	rate->idx = ((nss - 1) << 4) | mcs;
}
static inline u8
ieee80211_rate_get_vht_mcs(const struct ieee80211_tx_rate *rate)
{
	return rate->idx & 0xF;
}
static inline u8
ieee80211_rate_get_vht_nss(const struct ieee80211_tx_rate *rate)
{
	return (rate->idx >> 4) + 1;
}
struct ieee80211_tx_info {
	u32 flags;
	u32 band:3,
	    status_data_idr:1,
	    status_data:13,
	    hw_queue:4,
	    tx_time_mc:1,
	    tx_time_est:10;
	union {
		struct {
			union {
				struct {
					struct ieee80211_tx_rate rates[
						IEEE80211_TX_MAX_RATES];
					s8 rts_cts_rate_idx;
					u8 use_rts:1;
					u8 use_cts_prot:1;
					u8 short_preamble:1;
					u8 skip_table:1;
					u8 antennas:2;
				};
				unsigned long jiffies;
			};
			struct ieee80211_vif *vif;
			struct ieee80211_key_conf *hw_key;
			u32 flags;
			codel_time_t enqueue_time;
		} control;
		struct {
			u64 cookie;
		} ack;
		struct {
			struct ieee80211_tx_rate rates[IEEE80211_TX_MAX_RATES];
			s32 ack_signal;
			u8 ampdu_ack_len;
			u8 ampdu_len;
			u8 antenna;
			u8 pad;
			u16 tx_time;
			u8 flags;
			u8 link_valid:1, link_id:4;
			void *status_driver_data[16 / sizeof(void *)];
		} status;
		struct {
			struct ieee80211_tx_rate driver_rates[
				IEEE80211_TX_MAX_RATES];
			u8 pad[4];
			void *rate_driver_data[
				IEEE80211_TX_INFO_RATE_DRIVER_DATA_SIZE / sizeof(void *)];
		};
		void *driver_data[
			IEEE80211_TX_INFO_DRIVER_DATA_SIZE / sizeof(void *)];
	};
};
struct ieee80211_rate_status {
	struct rate_info rate_idx;
	u8 try_count;
	u8 tx_power_idx;
};
struct ieee80211_tx_status {
	struct ieee80211_sta *sta;
	struct ieee80211_tx_info *info;
	struct sk_buff *skb;
	struct ieee80211_rate_status *rates;
	ktime_t ack_hwtstamp;
	u8 n_rates;
	struct list_head *free_list;
};
struct ieee80211_scan_ies {
	const u8 *ies[NUM_NL80211_BANDS];
	size_t len[NUM_NL80211_BANDS];
	const u8 *common_ies;
	size_t common_ie_len;
};
static inline struct ieee80211_tx_info *IEEE80211_SKB_CB(struct sk_buff *skb)
{
	return (struct ieee80211_tx_info *)skb->cb;
}
static inline struct ieee80211_rx_status *IEEE80211_SKB_RXCB(struct sk_buff *skb)
{
	return (struct ieee80211_rx_status *)skb->cb;
}
enum mac80211_rx_flags {
	RX_FLAG_MMIC_ERROR		= BIT(0),
	RX_FLAG_DECRYPTED		= BIT(1),
	RX_FLAG_ONLY_MONITOR		= BIT(2),
	RX_FLAG_MMIC_STRIPPED		= BIT(3),
	RX_FLAG_IV_STRIPPED		= BIT(4),
	RX_FLAG_FAILED_FCS_CRC		= BIT(5),
	RX_FLAG_FAILED_PLCP_CRC 	= BIT(6),
	RX_FLAG_MACTIME_IS_RTAP_TS64	= BIT(7),
	RX_FLAG_NO_SIGNAL_VAL		= BIT(8),
	RX_FLAG_AMPDU_DETAILS		= BIT(9),
	RX_FLAG_PN_VALIDATED		= BIT(10),
	RX_FLAG_DUP_VALIDATED		= BIT(11),
	RX_FLAG_AMPDU_LAST_KNOWN	= BIT(12),
	RX_FLAG_AMPDU_IS_LAST		= BIT(13),
	RX_FLAG_AMPDU_DELIM_CRC_ERROR	= BIT(14),
	RX_FLAG_MACTIME			= BIT(16) | BIT(17),
	RX_FLAG_MACTIME_PLCP_START	= 1 << 16,
	RX_FLAG_MACTIME_START		= 2 << 16,
	RX_FLAG_MACTIME_END		= 3 << 16,
	RX_FLAG_SKIP_MONITOR		= BIT(18),
	RX_FLAG_AMSDU_MORE		= BIT(19),
	RX_FLAG_RADIOTAP_TLV_AT_END	= BIT(20),
	RX_FLAG_MIC_STRIPPED		= BIT(21),
	RX_FLAG_ALLOW_SAME_PN		= BIT(22),
	RX_FLAG_ICV_STRIPPED		= BIT(23),
	RX_FLAG_AMPDU_EOF_BIT		= BIT(24),
	RX_FLAG_AMPDU_EOF_BIT_KNOWN	= BIT(25),
	RX_FLAG_RADIOTAP_HE		= BIT(26),
	RX_FLAG_RADIOTAP_HE_MU		= BIT(27),
	RX_FLAG_RADIOTAP_LSIG		= BIT(28),
	RX_FLAG_NO_PSDU			= BIT(29),
	RX_FLAG_8023			= BIT(30),
	RX_FLAG_RADIOTAP_VHT		= BIT(31),
};
enum mac80211_rx_encoding_flags {
	RX_ENC_FLAG_SHORTPRE		= BIT(0),
	RX_ENC_FLAG_SHORT_GI		= BIT(2),
	RX_ENC_FLAG_HT_GF		= BIT(3),
	RX_ENC_FLAG_STBC_MASK		= BIT(4) | BIT(5),
	RX_ENC_FLAG_LDPC		= BIT(6),
	RX_ENC_FLAG_BF			= BIT(7),
};
#define RX_ENC_FLAG_STBC_SHIFT		4
enum mac80211_rx_encoding {
	RX_ENC_LEGACY = 0,
	RX_ENC_HT,
	RX_ENC_VHT,
	RX_ENC_HE,
	RX_ENC_EHT,
	RX_ENC_UHR,
	RX_ENC_S1G,
};
struct ieee80211_rx_status {
	u64 mactime;
	union {
		u64 boottime_ns;
		ktime_t ack_tx_hwtstamp;
	};
	u32 device_timestamp;
	u32 ampdu_reference;
	u32 flag;
	u16 freq: 13, freq_offset: 1;
	u8 enc_flags;
	u8 encoding:3, bw:4;
	union {
		struct {
			u8 he_ru:3;
			u8 he_gi:2;
			u8 he_dcm:1;
		} __packed;
		struct {
			u8 ru:4;
			u8 gi:2;
		} __packed eht;
		struct {
			u8 ru:4;
			u8 gi:2;
			u8 elr:1;
			u8 im:1;
		} __packed uhr;
	} __packed;
	u8 rate_idx;
	u8 nss;
	u8 rx_flags;
	u8 band;
	u8 antenna;
	s8 signal;
	u8 chains;
	s8 chain_signal[IEEE80211_MAX_CHAINS];
	u8 zero_length_psdu_type;
	u8 link_id:4;
};
static_assert(sizeof(struct ieee80211_rx_status) <= sizeof_field(struct sk_buff, cb));
enum ieee80211_conf_flags {
	IEEE80211_CONF_MONITOR		= (1<<0),
	IEEE80211_CONF_PS		= (1<<1),
	IEEE80211_CONF_IDLE		= (1<<2),
	IEEE80211_CONF_OFFCHANNEL	= (1<<3),
};
enum ieee80211_conf_changed {
	IEEE80211_CONF_CHANGE_SMPS		= BIT(1),
	IEEE80211_CONF_CHANGE_LISTEN_INTERVAL	= BIT(2),
	IEEE80211_CONF_CHANGE_MONITOR		= BIT(3),
	IEEE80211_CONF_CHANGE_PS		= BIT(4),
	IEEE80211_CONF_CHANGE_POWER		= BIT(5),
	IEEE80211_CONF_CHANGE_CHANNEL		= BIT(6),
	IEEE80211_CONF_CHANGE_RETRY_LIMITS	= BIT(7),
	IEEE80211_CONF_CHANGE_IDLE		= BIT(8),
};
enum ieee80211_smps_mode {
	IEEE80211_SMPS_AUTOMATIC,
	IEEE80211_SMPS_OFF,
	IEEE80211_SMPS_STATIC,
	IEEE80211_SMPS_DYNAMIC,
	IEEE80211_SMPS_NUM_MODES,
};
struct ieee80211_conf {
	u32 flags;
	int power_level, dynamic_ps_timeout;
	u16 listen_interval;
	u8 ps_dtim_period;
	u8 long_frame_max_tx_count, short_frame_max_tx_count;
	struct cfg80211_chan_def chandef;
	bool radar_enabled;
	enum ieee80211_smps_mode smps_mode;
};
struct ieee80211_channel_switch {
	u64 timestamp;
	u32 device_timestamp;
	bool block_tx;
	struct cfg80211_chan_def chandef;
	u8 count;
	u8 link_id;
	u32 delay;
};
enum ieee80211_vif_flags {
	IEEE80211_VIF_BEACON_FILTER		= BIT(0),
	IEEE80211_VIF_SUPPORTS_CQM_RSSI		= BIT(1),
	IEEE80211_VIF_SUPPORTS_UAPSD		= BIT(2),
	IEEE80211_VIF_GET_NOA_UPDATE		= BIT(3),
	IEEE80211_VIF_EML_ACTIVE	        = BIT(4),
	IEEE80211_VIF_IGNORE_OFDMA_WIDER_BW	= BIT(5),
	IEEE80211_VIF_REMOVE_AP_AFTER_DISASSOC	= BIT(6),
};
enum ieee80211_offload_flags {
	IEEE80211_OFFLOAD_ENCAP_ENABLED		= BIT(0),
	IEEE80211_OFFLOAD_ENCAP_4ADDR		= BIT(1),
	IEEE80211_OFFLOAD_DECAP_ENABLED		= BIT(2),
	IEEE80211_OFFLOAD_ENCAP_MCAST		= BIT(3),
};
#define IEEE80211_NAN_AVAIL_BLOB_MAX_LEN	54
struct ieee80211_eml_params {
	u8 link_id;
	u8 control;
	u16 link_bitmap;
	u8 emlmr_mcs_map_count;
	u8 emlmr_mcs_map_bw[9];
};
struct ieee80211_nan_sched_cfg {
	struct ieee80211_nan_channel channels[IEEE80211_NAN_MAX_CHANNELS];
	struct ieee80211_nan_channel *schedule[CFG80211_NAN_SCHED_NUM_TIME_SLOTS];
	u8 avail_blob[IEEE80211_NAN_AVAIL_BLOB_MAX_LEN];
	u16 avail_blob_len;
	bool deferred;
};
struct ieee80211_vif_cfg {
	bool assoc, ibss_joined;
	bool ibss_creator;
	bool ps;
	u16 aid;
	u16 eml_cap;
	u16 eml_med_sync_delay;
	u16 mld_capa_op;
	__be32 arp_addr_list[IEEE80211_BSS_ARP_ADDR_LIST_LEN];
	int arp_addr_cnt;
	u8 ssid[IEEE80211_MAX_SSID_LEN];
	size_t ssid_len;
	bool s1g;
	bool idle;
	u8 ap_addr[ETH_ALEN] __aligned(2);
	struct ieee80211_nan_sched_cfg nan_sched;
};
#define IEEE80211_TTLM_NUM_TIDS 8
struct ieee80211_neg_ttlm {
	u16 downlink[IEEE80211_TTLM_NUM_TIDS];
	u16 uplink[IEEE80211_TTLM_NUM_TIDS];
	bool valid;
};
enum ieee80211_neg_ttlm_res {
	NEG_TTLM_RES_ACCEPT,
	NEG_TTLM_RES_REJECT,
	NEG_TTLM_RES_SUGGEST_PREFERRED
};
struct ieee80211_vif {
	enum nl80211_iftype type;
	struct ieee80211_vif_cfg cfg;
	struct ieee80211_bss_conf bss_conf;
	struct ieee80211_bss_conf __rcu *link_conf[IEEE80211_MLD_MAX_NUM_LINKS];
	u16 valid_links, active_links, dormant_links, suspended_links;
	struct ieee80211_neg_ttlm neg_ttlm;
	u8 addr[ETH_ALEN] __aligned(2);
	bool addr_valid;
	bool p2p;
	u8 cab_queue;
	u8 hw_queue[IEEE80211_NUM_ACS];
	struct ieee80211_txq *txq;
	struct ieee80211_txq *txq_mgmt;
	netdev_features_t netdev_features;
	u32 driver_flags;
	u32 offload_flags;
#ifdef CONFIG_MAC80211_DEBUGFS
	struct dentry *debugfs_dir;
#endif
	bool probe_req_reg;
	bool rx_mcast_action_reg;
	u8 drv_priv[] __aligned(sizeof(void *));
};
static inline u16 ieee80211_vif_usable_links(const struct ieee80211_vif *vif)
{
	return vif->valid_links & ~vif->dormant_links;
}
static inline bool ieee80211_vif_is_mld(const struct ieee80211_vif *vif)
{
	return vif->valid_links != 0;
}
#define for_each_vif_active_link(vif, link, link_id)				\
	for (link_id = 0; link_id < ARRAY_SIZE((vif)->link_conf); link_id++)	\
		if ((!(vif)->active_links ||					\
		     (vif)->active_links & BIT(link_id)) &&			\
		    (link = link_conf_dereference_check(vif, link_id)))
struct ieee80211_vif *wdev_to_ieee80211_vif(struct wireless_dev *wdev);
struct wireless_dev *ieee80211_vif_to_wdev(struct ieee80211_vif *vif);
static inline bool lockdep_vif_wiphy_mutex_held(struct ieee80211_vif *vif)
{
	return lockdep_is_held(&ieee80211_vif_to_wdev(vif)->wiphy->mtx);
}
#define link_conf_dereference_protected(vif, link_id)		\
	rcu_dereference_protected((vif)->link_conf[link_id],	\
				  lockdep_vif_wiphy_mutex_held(vif))
#define link_conf_dereference_check(vif, link_id)		\
	rcu_dereference_check((vif)->link_conf[link_id],	\
			      lockdep_vif_wiphy_mutex_held(vif))
enum ieee80211_key_flags {
	IEEE80211_KEY_FLAG_GENERATE_IV_MGMT	= BIT(0),
	IEEE80211_KEY_FLAG_GENERATE_IV		= BIT(1),
	IEEE80211_KEY_FLAG_GENERATE_MMIC	= BIT(2),
	IEEE80211_KEY_FLAG_PAIRWISE		= BIT(3),
	IEEE80211_KEY_FLAG_SW_MGMT_TX		= BIT(4),
	IEEE80211_KEY_FLAG_PUT_IV_SPACE		= BIT(5),
	IEEE80211_KEY_FLAG_RX_MGMT		= BIT(6),
	IEEE80211_KEY_FLAG_RESERVE_TAILROOM	= BIT(7),
	IEEE80211_KEY_FLAG_PUT_MIC_SPACE	= BIT(8),
	IEEE80211_KEY_FLAG_NO_AUTO_TX		= BIT(9),
	IEEE80211_KEY_FLAG_GENERATE_MMIE	= BIT(10),
	IEEE80211_KEY_FLAG_SPP_AMSDU		= BIT(11),
	IEEE80211_KEY_FLAG_CIP			= BIT(12),
};
struct ieee80211_key_conf {
	atomic64_t tx_pn;
	u32 cipher;
	u8 icv_len;
	u8 iv_len;
	u8 hw_key_idx;
	s8 keyidx;
	u16 flags;
	s8 link_id;
	u8 keylen;
	u8 key[];
};
#define IEEE80211_MAX_PN_LEN	16
#define TKIP_PN_TO_IV16(pn) ((u16)(pn & 0xffff))
#define TKIP_PN_TO_IV32(pn) ((u32)((pn >> 16) & 0xffffffff))
struct ieee80211_key_seq {
	union {
		struct {
			u32 iv32;
			u16 iv16;
		} tkip;
		struct {
			u8 pn[6];
		} ccmp;
		struct {
			u8 pn[6];
		} aes_cmac;
		struct {
			u8 pn[6];
		} aes_gmac;
		struct {
			u8 pn[6];
		} gcmp;
		struct {
			u8 seq[IEEE80211_MAX_PN_LEN];
			u8 seq_len;
		} hw;
	};
};
enum set_key_cmd {
	SET_KEY, DISABLE_KEY,
};
enum ieee80211_sta_state {
	IEEE80211_STA_NOTEXIST,
	IEEE80211_STA_NONE,
	IEEE80211_STA_AUTH,
	IEEE80211_STA_ASSOC,
	IEEE80211_STA_AUTHORIZED,
};
enum ieee80211_sta_rx_bandwidth {
	IEEE80211_STA_RX_BW_20 = 0,
	IEEE80211_STA_RX_BW_40,
	IEEE80211_STA_RX_BW_80,
	IEEE80211_STA_RX_BW_160,
	IEEE80211_STA_RX_BW_320,
};
#define IEEE80211_STA_RX_BW_MAX	IEEE80211_STA_RX_BW_320
struct ieee80211_sta_rates {
	struct rcu_head rcu_head;
	struct {
		s8 idx;
		u8 count;
		u8 count_cts;
		u8 count_rts;
		u16 flags;
	} rate[IEEE80211_TX_RATE_TABLE_SIZE];
};
struct ieee80211_sta_txpwr {
	s16 power;
	enum nl80211_tx_power_setting type;
};
struct ieee80211_sta_aggregates {
	u16 max_amsdu_len;
	u16 max_rc_amsdu_len;
	u16 max_tid_amsdu_len[IEEE80211_NUM_TIDS];
};
struct ieee80211_link_sta {
	struct ieee80211_sta *sta;
	u8 addr[ETH_ALEN];
	u8 link_id;
	enum ieee80211_smps_mode smps_mode;
	u32 supp_rates[NUM_NL80211_BANDS];
	struct ieee80211_sta_ht_cap ht_cap;
	struct ieee80211_sta_vht_cap vht_cap;
	struct ieee80211_sta_he_cap he_cap;
	struct ieee80211_he_6ghz_capa he_6ghz_capa;
	struct ieee80211_sta_eht_cap eht_cap;
	struct ieee80211_sta_uhr_cap uhr_cap;
	struct ieee80211_sta_s1g_cap s1g_cap;
	u8 cip_cap;
	struct ieee80211_sta_aggregates agg;
	u8 rx_nss;
	enum ieee80211_sta_rx_bandwidth bandwidth;
	struct ieee80211_sta_txpwr txpwr;
};
struct ieee80211_sta {
	u8 addr[ETH_ALEN] __aligned(2);
	u16 aid;
	u16 max_rx_aggregation_subframes;
	bool wme;
	u8 uapsd_queues;
	u8 max_sp;
	struct ieee80211_sta_rates __rcu *rates;
	bool tdls;
	bool tdls_initiator;
	bool mfp;
	bool mlo;
	bool spp_amsdu;
	u8 max_amsdu_subframes;
	u16 eml_cap;
	bool cip;
	bool twt_protected;
	struct ieee80211_sta_aggregates *cur;
	bool support_p2p_ps;
	struct ieee80211_txq *txq[IEEE80211_NUM_TIDS + 1];
	u16 valid_links;
	u16 ext_mld_capa_ops;
	bool epp_peer;
	struct ieee80211_link_sta deflink;
	struct ieee80211_link_sta __rcu *link[IEEE80211_MLD_MAX_NUM_LINKS];
	struct ieee80211_sta __rcu *nmi;
	struct ieee80211_nan_peer_sched *nan_sched;
	u8 drv_priv[] __aligned(sizeof(void *));
};
#ifdef CONFIG_LOCKDEP
bool lockdep_sta_mutex_held(struct ieee80211_sta *pubsta);
#else
static inline bool lockdep_sta_mutex_held(struct ieee80211_sta *pubsta)
{
	return true;
}
#endif
#define link_sta_dereference_protected(sta, link_id)		\
	rcu_dereference_protected((sta)->link[link_id],		\
				  lockdep_sta_mutex_held(sta))
#define link_sta_dereference_check(sta, link_id)		\
	rcu_dereference_check((sta)->link[link_id],		\
			      lockdep_sta_mutex_held(sta))
#define for_each_sta_active_link(vif, sta, link_sta, link_id)			\
	for (link_id = 0; link_id < ARRAY_SIZE((sta)->link); link_id++)		\
		if ((!(vif)->active_links ||					\
		     (vif)->active_links & BIT(link_id)) &&			\
		    ((link_sta) = link_sta_dereference_check(sta, link_id)))
enum sta_notify_cmd {
	STA_NOTIFY_SLEEP, STA_NOTIFY_AWAKE,
};
struct ieee80211_tx_control {
	struct ieee80211_sta *sta;
};
struct ieee80211_txq {
	struct ieee80211_vif *vif;
	struct ieee80211_sta *sta;
	u8 tid;
	u8 ac;
	u8 drv_priv[] __aligned(sizeof(void *));
};
enum ieee80211_hw_flags {
	IEEE80211_HW_HAS_RATE_CONTROL,
	IEEE80211_HW_RX_INCLUDES_FCS,
	IEEE80211_HW_HOST_BROADCAST_PS_BUFFERING,
	IEEE80211_HW_SIGNAL_UNSPEC,
	IEEE80211_HW_SIGNAL_DBM,
	IEEE80211_HW_NEED_DTIM_BEFORE_ASSOC,
	IEEE80211_HW_SPECTRUM_MGMT,
	IEEE80211_HW_AMPDU_AGGREGATION,
	IEEE80211_HW_SUPPORTS_PS,
	IEEE80211_HW_PS_NULLFUNC_STACK,
	IEEE80211_HW_SUPPORTS_DYNAMIC_PS,
	IEEE80211_HW_MFP_CAPABLE,
	IEEE80211_HW_WANT_MONITOR_VIF,
	IEEE80211_HW_NO_VIRTUAL_MONITOR,
	IEEE80211_HW_NO_AUTO_VIF,
	IEEE80211_HW_SW_CRYPTO_CONTROL,
	IEEE80211_HW_SUPPORT_FAST_XMIT,
	IEEE80211_HW_REPORTS_TX_ACK_STATUS,
	IEEE80211_HW_CONNECTION_MONITOR,
	IEEE80211_HW_QUEUE_CONTROL,
	IEEE80211_HW_SUPPORTS_PER_STA_GTK,
	IEEE80211_HW_AP_LINK_PS,
	IEEE80211_HW_TX_AMPDU_SETUP_IN_HW,
	IEEE80211_HW_SUPPORTS_RC_TABLE,
	IEEE80211_HW_P2P_DEV_ADDR_FOR_INTF,
	IEEE80211_HW_TIMING_BEACON_ONLY,
	IEEE80211_HW_SUPPORTS_HT_CCK_RATES,
	IEEE80211_HW_CHANCTX_STA_CSA,
	IEEE80211_HW_SUPPORTS_CLONED_SKBS,
	IEEE80211_HW_SINGLE_SCAN_ON_ALL_BANDS,
	IEEE80211_HW_TDLS_WIDER_BW,
	IEEE80211_HW_SUPPORTS_AMSDU_IN_AMPDU,
	IEEE80211_HW_BEACON_TX_STATUS,
	IEEE80211_HW_NEEDS_UNIQUE_STA_ADDR,
	IEEE80211_HW_SUPPORTS_REORDERING_BUFFER,
	IEEE80211_HW_USES_RSS,
	IEEE80211_HW_TX_AMSDU,
	IEEE80211_HW_TX_FRAG_LIST,
	IEEE80211_HW_REPORTS_LOW_ACK,
	IEEE80211_HW_SUPPORTS_TX_FRAG,
	IEEE80211_HW_SUPPORTS_TDLS_BUFFER_STA,
	IEEE80211_HW_DOESNT_SUPPORT_QOS_NDP,
	IEEE80211_HW_BUFF_MMPDU_TXQ,
	IEEE80211_HW_SUPPORTS_VHT_EXT_NSS_BW,
	IEEE80211_HW_STA_MMPDU_TXQ,
	IEEE80211_HW_TX_STATUS_NO_AMPDU_LEN,
	IEEE80211_HW_SUPPORTS_MULTI_BSSID,
	IEEE80211_HW_SUPPORTS_ONLY_HE_MULTI_BSSID,
	IEEE80211_HW_AMPDU_KEYBORDER_SUPPORT,
	IEEE80211_HW_SUPPORTS_TX_ENCAP_OFFLOAD,
	IEEE80211_HW_SUPPORTS_RX_DECAP_OFFLOAD,
	IEEE80211_HW_SUPPORTS_CONC_MON_RX_DECAP,
	IEEE80211_HW_DETECTS_COLOR_COLLISION,
	IEEE80211_HW_MLO_MCAST_MULTI_LINK_TX,
	IEEE80211_HW_DISALLOW_PUNCTURING,
	IEEE80211_HW_HANDLES_QUIET_CSA,
	IEEE80211_HW_STRICT,
	IEEE80211_HW_SUPPORTS_NDP_BLOCKACK,
	NUM_IEEE80211_HW_FLAGS
};
struct ieee80211_hw {
	struct ieee80211_conf conf;
	struct wiphy *wiphy;
	const char *rate_control_algorithm;
	void *priv;
	unsigned long flags[BITS_TO_LONGS(NUM_IEEE80211_HW_FLAGS)];
	unsigned int extra_tx_headroom;
	unsigned int extra_beacon_tailroom;
	int vif_data_size;
	int sta_data_size;
	int chanctx_data_size;
	int txq_data_size;
	u16 queues;
	u16 max_listen_interval;
	s8 max_signal;
	u8 max_rates;
	u8 max_report_rates;
	u8 max_rate_tries;
	u16 max_rx_aggregation_subframes;
	u16 max_tx_aggregation_subframes;
	u8 max_tx_fragments;
	u8 offchannel_tx_hw_queue;
	u8 radiotap_mcs_details;
	u16 radiotap_vht_details;
	struct {
		int units_pos;
		s16 accuracy;
	} radiotap_timestamp;
	netdev_features_t netdev_features;
	u8 uapsd_queues;
	u8 uapsd_max_sp_len;
	u8 max_nan_de_entries;
	u8 tx_sk_pacing_shift;
	u8 weight_multiplier;
	u32 max_mtu;
	const s8 *tx_power_levels;
	u8 max_txpwr_levels_idx;
};
static inline bool _ieee80211_hw_check(struct ieee80211_hw *hw,
				       enum ieee80211_hw_flags flg)
{
	return test_bit(flg, hw->flags);
}
#define ieee80211_hw_check(hw, flg)	_ieee80211_hw_check(hw, IEEE80211_HW_##flg)
static inline void _ieee80211_hw_set(struct ieee80211_hw *hw,
				     enum ieee80211_hw_flags flg)
{
	return __set_bit(flg, hw->flags);
}
#define ieee80211_hw_set(hw, flg)	_ieee80211_hw_set(hw, IEEE80211_HW_##flg)
struct ieee80211_scan_request {
	struct ieee80211_scan_ies ies;
	struct cfg80211_scan_request req;
};
struct ieee80211_tdls_ch_sw_params {
	struct ieee80211_sta *sta;
	struct cfg80211_chan_def *chandef;
	u8 action_code;
	u32 status;
	u32 timestamp;
	u16 switch_time;
	u16 switch_timeout;
	struct sk_buff *tmpl_skb;
	u32 ch_sw_tm_ie;
};
struct ieee80211_hw *wiphy_to_ieee80211_hw(struct wiphy *wiphy);
static inline void SET_IEEE80211_DEV(struct ieee80211_hw *hw, struct device *dev)
{
	set_wiphy_dev(hw->wiphy, dev);
}
static inline void SET_IEEE80211_PERM_ADDR(struct ieee80211_hw *hw, const u8 *addr)
{
	memcpy(hw->wiphy->perm_addr, addr, ETH_ALEN);
}
void ieee80211_free_txskb(struct ieee80211_hw *hw, struct sk_buff *skb);
void ieee80211_purge_tx_queue(struct ieee80211_hw *hw,
			      struct sk_buff_head *skbs);
enum ieee80211_filter_flags {
	FIF_ALLMULTI		= 1<<1,
	FIF_FCSFAIL		= 1<<2,
	FIF_PLCPFAIL		= 1<<3,
	FIF_BCN_PRBRESP_PROMISC	= 1<<4,
	FIF_CONTROL		= 1<<5,
	FIF_OTHER_BSS		= 1<<6,
	FIF_PSPOLL		= 1<<7,
	FIF_PROBE_REQ		= 1<<8,
	FIF_MCAST_ACTION	= 1<<9,
};
enum ieee80211_ampdu_mlme_action {
	IEEE80211_AMPDU_RX_START,
	IEEE80211_AMPDU_RX_STOP,
	IEEE80211_AMPDU_TX_START,
	IEEE80211_AMPDU_TX_STOP_CONT,
	IEEE80211_AMPDU_TX_STOP_FLUSH,
	IEEE80211_AMPDU_TX_STOP_FLUSH_CONT,
	IEEE80211_AMPDU_TX_OPERATIONAL,
};
#define IEEE80211_AMPDU_TX_START_IMMEDIATE 1
#define IEEE80211_AMPDU_TX_START_DELAY_ADDBA 2
struct ieee80211_ampdu_params {
	enum ieee80211_ampdu_mlme_action action;
	struct ieee80211_sta *sta;
	u16 tid;
	u16 ssn;
	u16 buf_size;
	bool amsdu;
	u16 timeout;
};
enum ieee80211_frame_release_type {
	IEEE80211_FRAME_RELEASE_PSPOLL,
	IEEE80211_FRAME_RELEASE_UAPSD,
};
enum ieee80211_rate_control_changed {
	IEEE80211_RC_BW_CHANGED		= BIT(0),
	IEEE80211_RC_SMPS_CHANGED	= BIT(1),
	IEEE80211_RC_SUPP_RATES_CHANGED	= BIT(2),
	IEEE80211_RC_NSS_CHANGED	= BIT(3),
};
enum ieee80211_roc_type {
	IEEE80211_ROC_TYPE_NORMAL = 0,
	IEEE80211_ROC_TYPE_MGMT_TX,
};
enum ieee80211_reconfig_type {
	IEEE80211_RECONFIG_TYPE_RESTART,
	IEEE80211_RECONFIG_TYPE_SUSPEND,
};
struct ieee80211_prep_tx_info {
	u16 duration;
	u16 subtype;
	u8 success:1, was_assoc:1;
	int link_id;
};
struct ieee80211_ops {
	void (*tx)(struct ieee80211_hw *hw,
		   struct ieee80211_tx_control *control,
		   struct sk_buff *skb);
	int (*start)(struct ieee80211_hw *hw);
	void (*stop)(struct ieee80211_hw *hw, bool suspend);
#ifdef CONFIG_PM
	int (*suspend)(struct ieee80211_hw *hw, struct cfg80211_wowlan *wowlan);
	int (*resume)(struct ieee80211_hw *hw);
	void (*set_wakeup)(struct ieee80211_hw *hw, bool enabled);
#endif
	int (*add_interface)(struct ieee80211_hw *hw,
			     struct ieee80211_vif *vif);
	int (*change_interface)(struct ieee80211_hw *hw,
				struct ieee80211_vif *vif,
				enum nl80211_iftype new_type, bool p2p);
	void (*remove_interface)(struct ieee80211_hw *hw,
				 struct ieee80211_vif *vif);
	int (*config)(struct ieee80211_hw *hw, int radio_idx, u32 changed);
	void (*bss_info_changed)(struct ieee80211_hw *hw,
				 struct ieee80211_vif *vif,
				 struct ieee80211_bss_conf *info,
				 u64 changed);
	void (*vif_cfg_changed)(struct ieee80211_hw *hw,
				struct ieee80211_vif *vif,
				u64 changed);
	void (*link_info_changed)(struct ieee80211_hw *hw,
				  struct ieee80211_vif *vif,
				  struct ieee80211_bss_conf *info,
				  u64 changed);
	int (*start_ap)(struct ieee80211_hw *hw, struct ieee80211_vif *vif,
			struct ieee80211_bss_conf *link_conf);
	void (*stop_ap)(struct ieee80211_hw *hw, struct ieee80211_vif *vif,
			struct ieee80211_bss_conf *link_conf);
	void (*update_beacon)(struct ieee80211_hw *hw,
			      struct ieee80211_vif *vif,
			      struct ieee80211_bss_conf *link_conf,
			      u64 changed);
	u64 (*prepare_multicast)(struct ieee80211_hw *hw,
				 struct netdev_hw_addr_list *mc_list);
	void (*configure_filter)(struct ieee80211_hw *hw,
				 unsigned int changed_flags,
				 unsigned int *total_flags,
				 u64 multicast);
	void (*config_iface_filter)(struct ieee80211_hw *hw,
				    struct ieee80211_vif *vif,
				    unsigned int filter_flags,
				    unsigned int changed_flags);
	int (*set_tim)(struct ieee80211_hw *hw, struct ieee80211_sta *sta,
		       bool set);
	int (*set_key)(struct ieee80211_hw *hw, enum set_key_cmd cmd,
		       struct ieee80211_vif *vif, struct ieee80211_sta *sta,
		       struct ieee80211_key_conf *key);
	void (*update_tkip_key)(struct ieee80211_hw *hw,
				struct ieee80211_vif *vif,
				struct ieee80211_key_conf *conf,
				struct ieee80211_sta *sta,
				u32 iv32, u16 *phase1key);
	void (*set_rekey_data)(struct ieee80211_hw *hw,
			       struct ieee80211_vif *vif,
			       struct cfg80211_gtk_rekey_data *data);
	void (*set_default_unicast_key)(struct ieee80211_hw *hw,
					struct ieee80211_vif *vif, int idx);
	int (*hw_scan)(struct ieee80211_hw *hw, struct ieee80211_vif *vif,
		       struct ieee80211_scan_request *req);
	void (*cancel_hw_scan)(struct ieee80211_hw *hw,
			       struct ieee80211_vif *vif);
	int (*sched_scan_start)(struct ieee80211_hw *hw,
				struct ieee80211_vif *vif,
				struct cfg80211_sched_scan_request *req,
				struct ieee80211_scan_ies *ies);
	int (*sched_scan_stop)(struct ieee80211_hw *hw,
			       struct ieee80211_vif *vif);
	void (*sw_scan_start)(struct ieee80211_hw *hw,
			      struct ieee80211_vif *vif,
			      const u8 *mac_addr);
	void (*sw_scan_complete)(struct ieee80211_hw *hw,
				 struct ieee80211_vif *vif);
	int (*get_stats)(struct ieee80211_hw *hw,
			 struct ieee80211_low_level_stats *stats);
	void (*get_key_seq)(struct ieee80211_hw *hw,
			    struct ieee80211_key_conf *key,
			    struct ieee80211_key_seq *seq);
	int (*set_frag_threshold)(struct ieee80211_hw *hw, int radio_idx,
				  u32 value);
	int (*set_rts_threshold)(struct ieee80211_hw *hw, int radio_idx,
				 u32 value);
	int (*sta_add)(struct ieee80211_hw *hw, struct ieee80211_vif *vif,
		       struct ieee80211_sta *sta);
	int (*sta_remove)(struct ieee80211_hw *hw, struct ieee80211_vif *vif,
			  struct ieee80211_sta *sta);
#ifdef CONFIG_MAC80211_DEBUGFS
	void (*vif_add_debugfs)(struct ieee80211_hw *hw,
				struct ieee80211_vif *vif);
	void (*link_add_debugfs)(struct ieee80211_hw *hw,
				 struct ieee80211_vif *vif,
				 struct ieee80211_bss_conf *link_conf,
				 struct dentry *dir);
	void (*sta_add_debugfs)(struct ieee80211_hw *hw,
				struct ieee80211_vif *vif,
				struct ieee80211_sta *sta,
				struct dentry *dir);
	void (*link_sta_add_debugfs)(struct ieee80211_hw *hw,
				     struct ieee80211_vif *vif,
				     struct ieee80211_link_sta *link_sta,
				     struct dentry *dir);
#endif
	void (*sta_notify)(struct ieee80211_hw *hw, struct ieee80211_vif *vif,
			enum sta_notify_cmd, struct ieee80211_sta *sta);
	int (*sta_set_txpwr)(struct ieee80211_hw *hw,
			     struct ieee80211_vif *vif,
			     struct ieee80211_sta *sta);
	int (*sta_state)(struct ieee80211_hw *hw, struct ieee80211_vif *vif,
			 struct ieee80211_sta *sta,
			 enum ieee80211_sta_state old_state,
			 enum ieee80211_sta_state new_state);
	void (*sta_pre_rcu_remove)(struct ieee80211_hw *hw,
				   struct ieee80211_vif *vif,
				   struct ieee80211_sta *sta);
	void (*link_sta_rc_update)(struct ieee80211_hw *hw,
				   struct ieee80211_vif *vif,
				   struct ieee80211_link_sta *link_sta,
				   u32 changed);
	void (*sta_rate_tbl_update)(struct ieee80211_hw *hw,
				    struct ieee80211_vif *vif,
				    struct ieee80211_sta *sta);
	void (*sta_statistics)(struct ieee80211_hw *hw,
			       struct ieee80211_vif *vif,
			       struct ieee80211_sta *sta,
			       struct station_info *sinfo);
	int (*sta_statistics_atomic)(struct ieee80211_hw *hw,
				     struct ieee80211_vif *vif,
				     struct ieee80211_sta *sta,
				     struct station_info *sinfo);
	int (*conf_tx)(struct ieee80211_hw *hw,
		       struct ieee80211_vif *vif,
		       unsigned int link_id, u16 ac,
		       const struct ieee80211_tx_queue_params *params);
	u64 (*get_tsf)(struct ieee80211_hw *hw, struct ieee80211_vif *vif);
	void (*set_tsf)(struct ieee80211_hw *hw, struct ieee80211_vif *vif,
			u64 tsf);
	void (*offset_tsf)(struct ieee80211_hw *hw, struct ieee80211_vif *vif,
			   s64 offset);
	void (*reset_tsf)(struct ieee80211_hw *hw, struct ieee80211_vif *vif);
	int (*tx_last_beacon)(struct ieee80211_hw *hw);
	void (*link_sta_statistics)(struct ieee80211_hw *hw,
				    struct ieee80211_vif *vif,
				    struct ieee80211_link_sta *link_sta,
				    struct link_station_info *link_sinfo);
	int (*link_sta_statistics_atomic)(struct ieee80211_hw *hw,
					  struct ieee80211_vif *vif,
					  struct ieee80211_link_sta *link_sta,
					  struct link_station_info *link_sinfo);
	int (*ampdu_action)(struct ieee80211_hw *hw,
			    struct ieee80211_vif *vif,
			    struct ieee80211_ampdu_params *params);
	int (*get_survey)(struct ieee80211_hw *hw, int idx,
		struct survey_info *survey);
	void (*rfkill_poll)(struct ieee80211_hw *hw);
	void (*set_coverage_class)(struct ieee80211_hw *hw, int radio_idx,
				   s16 coverage_class);
#ifdef CONFIG_NL80211_TESTMODE
	int (*testmode_cmd)(struct ieee80211_hw *hw, struct ieee80211_vif *vif,
			    void *data, int len);
	int (*testmode_dump)(struct ieee80211_hw *hw, struct sk_buff *skb,
			     struct netlink_callback *cb,
			     void *data, int len);
#endif
	void (*flush)(struct ieee80211_hw *hw, struct ieee80211_vif *vif,
		      u32 queues, bool drop);
	void (*flush_sta)(struct ieee80211_hw *hw, struct ieee80211_vif *vif,
			  struct ieee80211_sta *sta);
	void (*channel_switch)(struct ieee80211_hw *hw,
			       struct ieee80211_vif *vif,
			       struct ieee80211_channel_switch *ch_switch);
	int (*set_antenna)(struct ieee80211_hw *hw, int radio_idx,
			   u32 tx_ant, u32 rx_ant);
	int (*get_antenna)(struct ieee80211_hw *hw, int radio_idx,
			   u32 *tx_ant, u32 *rx_ant);
	int (*remain_on_channel)(struct ieee80211_hw *hw,
				 struct ieee80211_vif *vif,
				 struct ieee80211_channel *chan,
				 int duration,
				 enum ieee80211_roc_type type);
	int (*cancel_remain_on_channel)(struct ieee80211_hw *hw,
					struct ieee80211_vif *vif);
	int (*set_ringparam)(struct ieee80211_hw *hw, u32 tx, u32 rx);
	void (*get_ringparam)(struct ieee80211_hw *hw,
			      u32 *tx, u32 *tx_max, u32 *rx, u32 *rx_max);
	bool (*tx_frames_pending)(struct ieee80211_hw *hw);
	int (*set_bitrate_mask)(struct ieee80211_hw *hw, struct ieee80211_vif *vif,
				const struct cfg80211_bitrate_mask *mask);
	void (*event_callback)(struct ieee80211_hw *hw,
			       struct ieee80211_vif *vif,
			       const struct ieee80211_event *event);
	void (*allow_buffered_frames)(struct ieee80211_hw *hw,
				      struct ieee80211_sta *sta,
				      u16 tids, int num_frames,
				      enum ieee80211_frame_release_type reason,
				      bool more_data);
	void (*release_buffered_frames)(struct ieee80211_hw *hw,
					struct ieee80211_sta *sta,
					u16 tids, int num_frames,
					enum ieee80211_frame_release_type reason,
					bool more_data);
	int	(*get_et_sset_count)(struct ieee80211_hw *hw,
				     struct ieee80211_vif *vif, int sset);
	void	(*get_et_stats)(struct ieee80211_hw *hw,
				struct ieee80211_vif *vif,
				struct ethtool_stats *stats, u64 *data);
	void	(*get_et_strings)(struct ieee80211_hw *hw,
				  struct ieee80211_vif *vif,
				  u32 sset, u8 *data);
	void	(*mgd_prepare_tx)(struct ieee80211_hw *hw,
				  struct ieee80211_vif *vif,
				  struct ieee80211_prep_tx_info *info);
	void	(*mgd_complete_tx)(struct ieee80211_hw *hw,
				   struct ieee80211_vif *vif,
				   struct ieee80211_prep_tx_info *info);
	void	(*mgd_protect_tdls_discover)(struct ieee80211_hw *hw,
					     struct ieee80211_vif *vif,
					     unsigned int link_id);
	int (*add_chanctx)(struct ieee80211_hw *hw,
			   struct ieee80211_chanctx_conf *ctx);
	void (*remove_chanctx)(struct ieee80211_hw *hw,
			       struct ieee80211_chanctx_conf *ctx);
	void (*change_chanctx)(struct ieee80211_hw *hw,
			       struct ieee80211_chanctx_conf *ctx,
			       u32 changed);
	int (*assign_vif_chanctx)(struct ieee80211_hw *hw,
				  struct ieee80211_vif *vif,
				  struct ieee80211_bss_conf *link_conf,
				  struct ieee80211_chanctx_conf *ctx);
	void (*unassign_vif_chanctx)(struct ieee80211_hw *hw,
				     struct ieee80211_vif *vif,
				     struct ieee80211_bss_conf *link_conf,
				     struct ieee80211_chanctx_conf *ctx);
	int (*switch_vif_chanctx)(struct ieee80211_hw *hw,
				  struct ieee80211_vif_chanctx_switch *vifs,
				  int n_vifs,
				  enum ieee80211_chanctx_switch_mode mode);
	void (*reconfig_complete)(struct ieee80211_hw *hw,
				  enum ieee80211_reconfig_type reconfig_type);
#if IS_ENABLED(CONFIG_IPV6)
	void (*ipv6_addr_change)(struct ieee80211_hw *hw,
				 struct ieee80211_vif *vif,
				 struct inet6_dev *idev);
#endif
	void (*channel_switch_beacon)(struct ieee80211_hw *hw,
				      struct ieee80211_vif *vif,
				      struct cfg80211_chan_def *chandef);
	int (*pre_channel_switch)(struct ieee80211_hw *hw,
				  struct ieee80211_vif *vif,
				  struct ieee80211_channel_switch *ch_switch);
	int (*post_channel_switch)(struct ieee80211_hw *hw,
				   struct ieee80211_vif *vif,
				   struct ieee80211_bss_conf *link_conf);
	void (*abort_channel_switch)(struct ieee80211_hw *hw,
				     struct ieee80211_vif *vif,
				     struct ieee80211_bss_conf *link_conf);
	void (*channel_switch_rx_beacon)(struct ieee80211_hw *hw,
					 struct ieee80211_vif *vif,
					 struct ieee80211_channel_switch *ch_switch);
	int (*join_ibss)(struct ieee80211_hw *hw, struct ieee80211_vif *vif);
	void (*leave_ibss)(struct ieee80211_hw *hw, struct ieee80211_vif *vif);
	u32 (*get_expected_throughput)(struct ieee80211_hw *hw,
				       struct ieee80211_sta *sta);
	int (*get_txpower)(struct ieee80211_hw *hw, struct ieee80211_vif *vif,
			   unsigned int link_id, int *dbm);
	int (*tdls_channel_switch)(struct ieee80211_hw *hw,
				   struct ieee80211_vif *vif,
				   struct ieee80211_sta *sta, u8 oper_class,
				   struct cfg80211_chan_def *chandef,
				   struct sk_buff *tmpl_skb, u32 ch_sw_tm_ie);
	void (*tdls_cancel_channel_switch)(struct ieee80211_hw *hw,
					   struct ieee80211_vif *vif,
					   struct ieee80211_sta *sta);
	void (*tdls_recv_channel_switch)(struct ieee80211_hw *hw,
					 struct ieee80211_vif *vif,
					 struct ieee80211_tdls_ch_sw_params *params);
	void (*wake_tx_queue)(struct ieee80211_hw *hw,
			      struct ieee80211_txq *txq);
	void (*sync_rx_queues)(struct ieee80211_hw *hw);
	int (*start_nan)(struct ieee80211_hw *hw,
			 struct ieee80211_vif *vif,
			 struct cfg80211_nan_conf *conf);
	int (*stop_nan)(struct ieee80211_hw *hw,
			struct ieee80211_vif *vif);
	int (*nan_change_conf)(struct ieee80211_hw *hw,
			       struct ieee80211_vif *vif,
			       struct cfg80211_nan_conf *conf, u32 changes);
	int (*add_nan_func)(struct ieee80211_hw *hw,
			    struct ieee80211_vif *vif,
			    const struct cfg80211_nan_func *nan_func);
	void (*del_nan_func)(struct ieee80211_hw *hw,
			    struct ieee80211_vif *vif,
			    u8 instance_id);
	int (*nan_peer_sched_changed)(struct ieee80211_hw *hw,
				      struct ieee80211_sta *sta);
	bool (*can_aggregate_in_amsdu)(struct ieee80211_hw *hw,
				       struct sk_buff *head,
				       struct sk_buff *skb);
	int (*get_ftm_responder_stats)(struct ieee80211_hw *hw,
				       struct ieee80211_vif *vif,
				       struct cfg80211_ftm_responder_stats *ftm_stats);
	int (*start_pmsr)(struct ieee80211_hw *hw, struct ieee80211_vif *vif,
			  struct cfg80211_pmsr_request *request);
	void (*abort_pmsr)(struct ieee80211_hw *hw, struct ieee80211_vif *vif,
			   struct cfg80211_pmsr_request *request);
	int (*set_tid_config)(struct ieee80211_hw *hw,
			      struct ieee80211_vif *vif,
			      struct ieee80211_sta *sta,
			      struct cfg80211_tid_config *tid_conf);
	int (*reset_tid_config)(struct ieee80211_hw *hw,
				struct ieee80211_vif *vif,
				struct ieee80211_sta *sta, u8 tids);
	void (*update_vif_offload)(struct ieee80211_hw *hw,
				   struct ieee80211_vif *vif);
	void (*sta_set_4addr)(struct ieee80211_hw *hw, struct ieee80211_vif *vif,
			      struct ieee80211_sta *sta, bool enabled);
	int (*set_sar_specs)(struct ieee80211_hw *hw,
			     const struct cfg80211_sar_specs *sar);
	void (*sta_set_decap_offload)(struct ieee80211_hw *hw,
				      struct ieee80211_vif *vif,
				      struct ieee80211_sta *sta, bool enabled);
	void (*add_twt_setup)(struct ieee80211_hw *hw,
			      struct ieee80211_sta *sta,
			      struct ieee80211_twt_setup *twt);
	void (*twt_teardown_request)(struct ieee80211_hw *hw,
				     struct ieee80211_sta *sta, u8 flowid);
	int (*set_radar_background)(struct ieee80211_hw *hw,
				    struct cfg80211_chan_def *chandef);
	int (*net_fill_forward_path)(struct ieee80211_hw *hw,
				     struct ieee80211_vif *vif,
				     struct ieee80211_sta *sta,
				     struct net_device_path_ctx *ctx,
				     struct net_device_path *path);
	bool (*can_activate_links)(struct ieee80211_hw *hw,
				   struct ieee80211_vif *vif,
				   u16 active_links);
	int (*change_vif_links)(struct ieee80211_hw *hw,
				struct ieee80211_vif *vif,
				u16 old_links, u16 new_links,
				struct ieee80211_bss_conf *old[IEEE80211_MLD_MAX_NUM_LINKS]);
	int (*change_sta_links)(struct ieee80211_hw *hw,
				struct ieee80211_vif *vif,
				struct ieee80211_sta *sta,
				u16 old_links, u16 new_links);
	int (*set_hw_timestamp)(struct ieee80211_hw *hw,
				struct ieee80211_vif *vif,
				struct cfg80211_set_hw_timestamp *hwts);
	int (*net_setup_tc)(struct ieee80211_hw *hw,
			    struct ieee80211_vif *vif,
			    struct net_device *dev,
			    enum tc_setup_type type,
			    void *type_data);
	enum ieee80211_neg_ttlm_res
	(*can_neg_ttlm)(struct ieee80211_hw *hw, struct ieee80211_vif *vif,
			struct ieee80211_neg_ttlm *ttlm);
	void (*prep_add_interface)(struct ieee80211_hw *hw,
				   enum nl80211_iftype type);
	int (*set_eml_op_mode)(struct ieee80211_hw *hw,
			       struct ieee80211_vif *vif,
			       struct ieee80211_sta *sta,
			       struct ieee80211_eml_params *eml_params);
};
struct ieee80211_hw *ieee80211_alloc_hw_nm(size_t priv_data_len,
					   const struct ieee80211_ops *ops,
					   const char *requested_name);
static inline
struct ieee80211_hw *ieee80211_alloc_hw(size_t priv_data_len,
					const struct ieee80211_ops *ops)
{
	return ieee80211_alloc_hw_nm(priv_data_len, ops, NULL);
}
int ieee80211_register_hw(struct ieee80211_hw *hw);
struct ieee80211_tpt_blink {
	int throughput;
	int blink_time;
};
enum ieee80211_tpt_led_trigger_flags {
	IEEE80211_TPT_LEDTRIG_FL_RADIO		= BIT(0),
	IEEE80211_TPT_LEDTRIG_FL_WORK		= BIT(1),
	IEEE80211_TPT_LEDTRIG_FL_CONNECTED	= BIT(2),
};
#ifdef CONFIG_MAC80211_LEDS
const char *__ieee80211_get_tx_led_name(struct ieee80211_hw *hw);
const char *__ieee80211_get_rx_led_name(struct ieee80211_hw *hw);
const char *__ieee80211_get_assoc_led_name(struct ieee80211_hw *hw);
const char *__ieee80211_get_radio_led_name(struct ieee80211_hw *hw);
const char *
__ieee80211_create_tpt_led_trigger(struct ieee80211_hw *hw,
				   unsigned int flags,
				   const struct ieee80211_tpt_blink *blink_table,
				   unsigned int blink_table_len);
#endif
static inline const char *
ieee80211_create_tpt_led_trigger(struct ieee80211_hw *hw, unsigned int flags,
				 const struct ieee80211_tpt_blink *blink_table,
				 unsigned int blink_table_len)
{
#ifdef CONFIG_MAC80211_LEDS
	return __ieee80211_create_tpt_led_trigger(hw, flags, blink_table,
						  blink_table_len);
#else
	return NULL;
#endif
}
void ieee80211_unregister_hw(struct ieee80211_hw *hw);
void ieee80211_free_hw(struct ieee80211_hw *hw);
void ieee80211_restart_hw(struct ieee80211_hw *hw);
void ieee80211_rx_list(struct ieee80211_hw *hw,
		       struct ieee80211_link_sta *link_sta,
		       struct sk_buff *skb, struct list_head *list);
void ieee80211_rx_napi(struct ieee80211_hw *hw,
		       struct ieee80211_link_sta *link_sta,
		       struct sk_buff *skb, struct napi_struct *napi);
void ieee80211_rx_irqsafe(struct ieee80211_hw *hw, struct sk_buff *skb);
void ieee80211_sta_ps_transition(struct ieee80211_sta *sta, bool start);
void ieee80211_sta_pspoll(struct ieee80211_sta *sta);
void ieee80211_sta_uapsd_trigger(struct ieee80211_sta *sta, u8 tid);
#define IEEE80211_TX_STATUS_HEADROOM	ALIGN(14, 4)
void ieee80211_sta_set_buffered(struct ieee80211_sta *sta,
				u8 tid, bool buffered);
void ieee80211_get_tx_rates(struct ieee80211_vif *vif,
			    struct ieee80211_sta *sta,
			    struct sk_buff *skb,
			    struct ieee80211_tx_rate *dest,
			    int max_rates);
void ieee80211_tx_rate_update(struct ieee80211_hw *hw,
			      struct ieee80211_sta *pubsta,
			      struct ieee80211_tx_info *info);
void ieee80211_tx_status_skb(struct ieee80211_hw *hw,
			     struct sk_buff *skb);
void ieee80211_tx_status_ext(struct ieee80211_hw *hw,
			     struct ieee80211_tx_status *status);
void ieee80211_tx_status_irqsafe(struct ieee80211_hw *hw,
				 struct sk_buff *skb);
void ieee80211_report_low_ack(struct ieee80211_sta *sta, u32 num_packets);
#define IEEE80211_MAX_CNTDWN_COUNTERS_NUM 2
struct ieee80211_mutable_offsets {
	u16 tim_offset;
	u16 tim_length;
	u16 cntdwn_counter_offs[IEEE80211_MAX_CNTDWN_COUNTERS_NUM];
	u16 mbssid_off;
};
struct sk_buff *
ieee80211_beacon_get_template(struct ieee80211_hw *hw,
			      struct ieee80211_vif *vif,
			      struct ieee80211_mutable_offsets *offs,
			      unsigned int link_id);
struct sk_buff *
ieee80211_beacon_get_template_ema_index(struct ieee80211_hw *hw,
					struct ieee80211_vif *vif,
					struct ieee80211_mutable_offsets *offs,
					unsigned int link_id, u8 ema_index);
struct ieee80211_ema_beacons {
	u8 cnt;
	struct {
		struct sk_buff *skb;
		struct ieee80211_mutable_offsets offs;
	} bcn[];
};
struct ieee80211_ema_beacons *
ieee80211_beacon_get_template_ema_list(struct ieee80211_hw *hw,
				       struct ieee80211_vif *vif,
				       unsigned int link_id);
void ieee80211_beacon_free_ema_list(struct ieee80211_ema_beacons *ema_beacons);
struct sk_buff *ieee80211_beacon_get_tim(struct ieee80211_hw *hw,
					 struct ieee80211_vif *vif,
					 u16 *tim_offset, u16 *tim_length,
					 unsigned int link_id);
static inline struct sk_buff *ieee80211_beacon_get(struct ieee80211_hw *hw,
						   struct ieee80211_vif *vif,
						   unsigned int link_id)
{
	return ieee80211_beacon_get_tim(hw, vif, NULL, NULL, link_id);
}
u8 ieee80211_beacon_update_cntdwn(struct ieee80211_vif *vif,
				  unsigned int link_id);
void ieee80211_beacon_set_cntdwn(struct ieee80211_vif *vif, u8 counter);
void ieee80211_csa_finish(struct ieee80211_vif *vif, unsigned int link_id);
bool ieee80211_beacon_cntdwn_is_complete(struct ieee80211_vif *vif,
					 unsigned int link_id);
void ieee80211_color_change_finish(struct ieee80211_vif *vif, u8 link_id);
struct sk_buff *ieee80211_proberesp_get(struct ieee80211_hw *hw,
					struct ieee80211_vif *vif);
struct sk_buff *ieee80211_pspoll_get(struct ieee80211_hw *hw,
				     struct ieee80211_vif *vif);
struct sk_buff *ieee80211_nullfunc_get(struct ieee80211_hw *hw,
				       struct ieee80211_vif *vif,
				       int link_id, bool qos_ok);
struct sk_buff *ieee80211_probereq_get(struct ieee80211_hw *hw,
				       const u8 *src_addr,
				       const u8 *ssid, size_t ssid_len,
				       size_t tailroom);
void ieee80211_rts_get(struct ieee80211_hw *hw, struct ieee80211_vif *vif,
		       const void *frame, size_t frame_len,
		       const struct ieee80211_tx_info *frame_txctl,
		       struct ieee80211_rts *rts);
__le16 ieee80211_rts_duration(struct ieee80211_hw *hw,
			      struct ieee80211_vif *vif, size_t frame_len,
			      const struct ieee80211_tx_info *frame_txctl);
void ieee80211_ctstoself_get(struct ieee80211_hw *hw,
			     struct ieee80211_vif *vif,
			     const void *frame, size_t frame_len,
			     const struct ieee80211_tx_info *frame_txctl,
			     struct ieee80211_cts *cts);
__le16 ieee80211_ctstoself_duration(struct ieee80211_hw *hw,
				    struct ieee80211_vif *vif,
				    size_t frame_len,
				    const struct ieee80211_tx_info *frame_txctl);
__le16 ieee80211_generic_frame_duration(struct ieee80211_hw *hw,
					struct ieee80211_vif *vif,
					enum nl80211_band band,
					size_t frame_len,
					struct ieee80211_rate *rate);
struct sk_buff *
ieee80211_get_buffered_bc(struct ieee80211_hw *hw, struct ieee80211_vif *vif);
void ieee80211_get_tkip_p1k_iv(struct ieee80211_key_conf *keyconf,
			       u32 iv32, u16 *p1k);
void ieee80211_get_tkip_rx_p1k(struct ieee80211_key_conf *keyconf,
			       const u8 *ta, u32 iv32, u16 *p1k);
void ieee80211_get_tkip_p2k(struct ieee80211_key_conf *keyconf,
			    struct sk_buff *skb, u8 *p2k);
u8 *ieee80211_tkip_add_iv(u8 *pos, struct ieee80211_key_conf *keyconf, u64 pn);
void ieee80211_get_key_rx_seq(struct ieee80211_key_conf *keyconf,
			      int tid, struct ieee80211_key_seq *seq);
void ieee80211_set_key_rx_seq(struct ieee80211_key_conf *keyconf,
			      int tid, struct ieee80211_key_seq *seq);
struct ieee80211_key_conf *
ieee80211_gtk_rekey_add(struct ieee80211_vif *vif,
			u8 idx, u8 *key_data, u8 key_len,
			int link_id, bool cigtk);
void ieee80211_gtk_rekey_notify(struct ieee80211_vif *vif, const u8 *bssid,
				const u8 *replay_ctr, gfp_t gfp);
void ieee80211_key_mic_failure(struct ieee80211_key_conf *keyconf);
void ieee80211_key_replay(struct ieee80211_key_conf *keyconf);
void ieee80211_wake_queue(struct ieee80211_hw *hw, int queue);
void ieee80211_stop_queue(struct ieee80211_hw *hw, int queue);
int ieee80211_queue_stopped(struct ieee80211_hw *hw, int queue);
void ieee80211_stop_queues(struct ieee80211_hw *hw);
void ieee80211_wake_queues(struct ieee80211_hw *hw);
void ieee80211_scan_completed(struct ieee80211_hw *hw,
			      struct cfg80211_scan_info *info);
void ieee80211_sched_scan_results(struct ieee80211_hw *hw);
void ieee80211_sched_scan_stopped(struct ieee80211_hw *hw);
enum ieee80211_interface_iteration_flags {
	IEEE80211_IFACE_ITER_NORMAL	= 0,
	IEEE80211_IFACE_ITER_RESUME_ALL	= BIT(0),
	IEEE80211_IFACE_ITER_ACTIVE	= BIT(1),
	IEEE80211_IFACE_SKIP_SDATA_NOT_IN_DRIVER	= BIT(2),
};
void ieee80211_iterate_interfaces(struct ieee80211_hw *hw, u32 iter_flags,
				  void (*iterator)(void *data, u8 *mac,
						   struct ieee80211_vif *vif),
				  void *data);
static inline void
ieee80211_iterate_active_interfaces(struct ieee80211_hw *hw, u32 iter_flags,
				    void (*iterator)(void *data, u8 *mac,
						     struct ieee80211_vif *vif),
				    void *data)
{
	ieee80211_iterate_interfaces(hw,
				     iter_flags | IEEE80211_IFACE_ITER_ACTIVE,
				     iterator, data);
}
void ieee80211_iterate_active_interfaces_atomic(struct ieee80211_hw *hw,
						u32 iter_flags,
						void (*iterator)(void *data,
						    u8 *mac,
						    struct ieee80211_vif *vif),
						void *data);
struct ieee80211_vif *
__ieee80211_iterate_interfaces(struct ieee80211_hw *hw,
			       struct ieee80211_vif *prev,
			       u32 iter_flags);
#define for_each_interface(vif, hw, flags)				\
	for (vif = __ieee80211_iterate_interfaces(hw, NULL, flags);	\
	     vif;							\
	     vif = __ieee80211_iterate_interfaces(hw, vif, flags))
#define for_each_active_interface(vif, hw)				\
	for_each_interface(vif, hw, IEEE80211_IFACE_ITER_ACTIVE)
static inline void
ieee80211_iterate_active_interfaces_mtx(struct ieee80211_hw *hw,
					u32 iter_flags,
					void (*iterator)(void *data, u8 *mac,
							 struct ieee80211_vif *vif),
					void *data)
{
	struct ieee80211_vif *vif;
	for_each_interface(vif, hw, iter_flags | IEEE80211_IFACE_ITER_ACTIVE)
		iterator(data, vif->addr, vif);
}
void ieee80211_iterate_stations_atomic(struct ieee80211_hw *hw,
				       void (*iterator)(void *data,
						struct ieee80211_sta *sta),
				       void *data);
struct ieee80211_sta *
__ieee80211_iterate_stations(struct ieee80211_hw *hw,
			     struct ieee80211_sta *prev);
#define for_each_station(sta, hw)					\
	for (sta = __ieee80211_iterate_stations(hw, NULL);		\
	     sta;							\
	     sta = __ieee80211_iterate_stations(hw, sta))
void ieee80211_queue_work(struct ieee80211_hw *hw, struct work_struct *work);
void ieee80211_queue_delayed_work(struct ieee80211_hw *hw,
				  struct delayed_work *dwork,
				  unsigned long delay);
void ieee80211_refresh_tx_agg_session_timer(struct ieee80211_sta *sta,
					    u16 tid);
int ieee80211_start_tx_ba_session(struct ieee80211_sta *sta, u16 tid,
				  u16 timeout);
void ieee80211_start_tx_ba_cb_irqsafe(struct ieee80211_vif *vif, const u8 *ra,
				      u16 tid);
int ieee80211_stop_tx_ba_session(struct ieee80211_sta *sta, u16 tid);
void ieee80211_stop_tx_ba_cb_irqsafe(struct ieee80211_vif *vif, const u8 *ra,
				     u16 tid);
struct ieee80211_sta *ieee80211_find_sta(struct ieee80211_vif *vif,
					 const u8 *addr);
struct ieee80211_sta *ieee80211_find_sta_by_ifaddr(struct ieee80211_hw *hw,
					       const u8 *addr,
					       const u8 *localaddr);
struct ieee80211_sta *
ieee80211_find_sta_by_link_addrs(struct ieee80211_hw *hw,
				 const u8 *addr,
				 const u8 *localaddr,
				 unsigned int *link_id);
void ieee80211_sta_block_awake(struct ieee80211_hw *hw,
			       struct ieee80211_sta *pubsta, bool block);
void ieee80211_sta_eosp(struct ieee80211_sta *pubsta);
void ieee80211_send_eosp_nullfunc(struct ieee80211_sta *pubsta, int tid);
void ieee80211_sta_recalc_aggregates(struct ieee80211_sta *pubsta);
void ieee80211_sta_register_airtime(struct ieee80211_sta *pubsta, u8 tid,
				    u32 tx_airtime, u32 rx_airtime);
bool
ieee80211_txq_airtime_check(struct ieee80211_hw *hw, struct ieee80211_txq *txq);
u32 ieee80211_txq_aql_pending(struct ieee80211_hw *hw,
			      struct ieee80211_txq *txq);
void ieee80211_iter_keys(struct ieee80211_hw *hw,
			 struct ieee80211_vif *vif,
			 void (*iter)(struct ieee80211_hw *hw,
				      struct ieee80211_vif *vif,
				      struct ieee80211_sta *sta,
				      struct ieee80211_key_conf *key,
				      void *data),
			 void *iter_data);
void ieee80211_iter_keys_rcu(struct ieee80211_hw *hw,
			     struct ieee80211_vif *vif,
			     void (*iter)(struct ieee80211_hw *hw,
					  struct ieee80211_vif *vif,
					  struct ieee80211_sta *sta,
					  struct ieee80211_key_conf *key,
					  void *data),
			     void *iter_data);
void ieee80211_iter_chan_contexts_atomic(
	struct ieee80211_hw *hw,
	void (*iter)(struct ieee80211_hw *hw,
		     struct ieee80211_chanctx_conf *chanctx_conf,
		     void *data),
	void *iter_data);
void ieee80211_iter_chan_contexts_mtx(
	struct ieee80211_hw *hw,
	void (*iter)(struct ieee80211_hw *hw,
		     struct ieee80211_chanctx_conf *chanctx_conf,
		     void *data),
	void *iter_data);
struct sk_buff *ieee80211_ap_probereq_get(struct ieee80211_hw *hw,
					  struct ieee80211_vif *vif);
void ieee80211_beacon_loss(struct ieee80211_vif *vif);
void ieee80211_connection_loss(struct ieee80211_vif *vif);
void ieee80211_disconnect(struct ieee80211_vif *vif, bool reconnect);
void ieee80211_resume_disconnect(struct ieee80211_vif *vif);
void ieee80211_hw_restart_disconnect(struct ieee80211_vif *vif);
void ieee80211_cqm_rssi_notify(struct ieee80211_vif *vif,
			       enum nl80211_cqm_rssi_threshold_event rssi_event,
			       s32 rssi_level,
			       gfp_t gfp);
void ieee80211_cqm_beacon_loss_notify(struct ieee80211_vif *vif, gfp_t gfp);
void ieee80211_radar_detected(struct ieee80211_hw *hw,
			      struct ieee80211_chanctx_conf *chanctx_conf);
void ieee80211_chswitch_done(struct ieee80211_vif *vif, bool success,
			     unsigned int link_id);
void ieee80211_channel_switch_disconnect(struct ieee80211_vif *vif);
void ieee80211_request_smps(struct ieee80211_vif *vif, unsigned int link_id,
			    enum ieee80211_smps_mode smps_mode);
void ieee80211_ready_on_channel(struct ieee80211_hw *hw);
void ieee80211_remain_on_channel_expired(struct ieee80211_hw *hw);
void ieee80211_stop_rx_ba_session(struct ieee80211_vif *vif, u16 ba_rx_bitmap,
				  const u8 *addr);
void ieee80211_mark_rx_ba_filtered_frames(struct ieee80211_sta *pubsta, u8 tid,
					  u16 ssn, u64 filtered,
					  u16 received_mpdus);
void ieee80211_send_bar(struct ieee80211_vif *vif, u8 *ra, u16 tid, u16 ssn);
void ieee80211_manage_rx_ba_offl(struct ieee80211_vif *vif, const u8 *addr,
				 unsigned int tid);
void ieee80211_rx_ba_timer_expired(struct ieee80211_vif *vif,
				   const u8 *addr, unsigned int tid);
struct ieee80211_tx_rate_control {
	struct ieee80211_hw *hw;
	struct ieee80211_supported_band *sband;
	struct ieee80211_bss_conf *bss_conf;
	struct sk_buff *skb;
	struct ieee80211_tx_rate reported_rate;
	bool rts, short_preamble;
	u32 rate_idx_mask;
	u8 *rate_idx_mcs_mask;
	bool bss;
};
enum rate_control_capabilities {
	RATE_CTRL_CAPA_VHT_EXT_NSS_BW = BIT(0),
	RATE_CTRL_CAPA_AMPDU_TRIGGER = BIT(1),
};
struct rate_control_ops {
	unsigned long capa;
	const char *name;
	void *(*alloc)(struct ieee80211_hw *hw);
	void (*add_debugfs)(struct ieee80211_hw *hw, void *priv,
			    struct dentry *debugfsdir);
	void (*free)(void *priv);
	void *(*alloc_sta)(void *priv, struct ieee80211_sta *sta, gfp_t gfp);
	void (*rate_init)(void *priv, struct ieee80211_supported_band *sband,
			  struct cfg80211_chan_def *chandef,
			  struct ieee80211_sta *sta, void *priv_sta);
	void (*rate_update)(void *priv, struct ieee80211_supported_band *sband,
			    struct cfg80211_chan_def *chandef,
			    struct ieee80211_sta *sta, void *priv_sta,
			    u32 changed);
	void (*free_sta)(void *priv, struct ieee80211_sta *sta,
			 void *priv_sta);
	void (*tx_status_ext)(void *priv,
			      struct ieee80211_supported_band *sband,
			      void *priv_sta, struct ieee80211_tx_status *st);
	void (*tx_status)(void *priv, struct ieee80211_supported_band *sband,
			  struct ieee80211_sta *sta, void *priv_sta,
			  struct sk_buff *skb);
	void (*get_rate)(void *priv, struct ieee80211_sta *sta, void *priv_sta,
			 struct ieee80211_tx_rate_control *txrc);
	void (*add_sta_debugfs)(void *priv, void *priv_sta,
				struct dentry *dir);
	u32 (*get_expected_throughput)(void *priv_sta);
};
int rate_control_set_rates(struct ieee80211_hw *hw,
			   struct ieee80211_sta *pubsta,
			   struct ieee80211_sta_rates *rates);
int ieee80211_rate_control_register(const struct rate_control_ops *ops);
void ieee80211_rate_control_unregister(const struct rate_control_ops *ops);
static inline enum nl80211_iftype
ieee80211_iftype_p2p(enum nl80211_iftype type, bool p2p)
{
	if (p2p) {
		switch (type) {
		case NL80211_IFTYPE_STATION:
			return NL80211_IFTYPE_P2P_CLIENT;
		case NL80211_IFTYPE_AP:
			return NL80211_IFTYPE_P2P_GO;
		default:
			break;
		}
	}
	return type;
}
static inline enum nl80211_iftype
ieee80211_vif_type_p2p(struct ieee80211_vif *vif)
{
	return ieee80211_iftype_p2p(vif->type, vif->p2p);
}
void ieee80211_update_mu_groups(struct ieee80211_vif *vif, unsigned int link_id,
				const u8 *membership, const u8 *position);
void ieee80211_enable_rssi_reports(struct ieee80211_vif *vif,
				   int rssi_min_thold,
				   int rssi_max_thold);
void ieee80211_disable_rssi_reports(struct ieee80211_vif *vif);
int ieee80211_ave_rssi(struct ieee80211_vif *vif, int link_id);
u64 ieee80211_calculate_rx_timestamp(struct ieee80211_hw *hw,
				     struct ieee80211_rx_status *status,
				     unsigned int mpdu_len,
				     unsigned int mpdu_offset);
void ieee80211_report_wowlan_wakeup(struct ieee80211_vif *vif,
				    struct cfg80211_wowlan_wakeup *wakeup,
				    gfp_t gfp);
bool ieee80211_tx_prepare_skb(struct ieee80211_hw *hw,
			      struct ieee80211_vif *vif, struct sk_buff *skb,
			      int band, struct ieee80211_sta **sta);
bool ieee80211_parse_tx_radiotap(struct sk_buff *skb,
				 struct net_device *dev,
				 const struct cfg80211_chan_def *chandef,
				 bool trim_fcs);
struct ieee80211_noa_data {
	u32 next_tsf;
	bool has_next_tsf;
	u8 absent;
	u8 count[IEEE80211_P2P_NOA_DESC_MAX];
	struct {
		u32 start;
		u32 duration;
		u32 interval;
	} desc[IEEE80211_P2P_NOA_DESC_MAX];
};
int ieee80211_parse_p2p_noa(const struct ieee80211_p2p_noa_attr *attr,
			    struct ieee80211_noa_data *data, u32 tsf);
void ieee80211_update_p2p_noa(struct ieee80211_noa_data *data, u32 tsf);
void ieee80211_tdls_oper_request(struct ieee80211_vif *vif, const u8 *peer,
				 enum nl80211_tdls_operation oper,
				 u16 reason_code, gfp_t gfp);
int ieee80211_reserve_tid(struct ieee80211_sta *sta, u8 tid);
void ieee80211_unreserve_tid(struct ieee80211_sta *sta, u8 tid);
struct sk_buff *ieee80211_tx_dequeue(struct ieee80211_hw *hw,
				     struct ieee80211_txq *txq);
void ieee80211_handle_wake_tx_queue(struct ieee80211_hw *hw,
				    struct ieee80211_txq *txq);
struct ieee80211_txq *ieee80211_next_txq(struct ieee80211_hw *hw, u8 ac);
void ieee80211_txq_schedule_start(struct ieee80211_hw *hw, u8 ac);
static inline void ieee80211_txq_schedule_end(struct ieee80211_hw *hw, u8 ac)
{
}
void __ieee80211_schedule_txq(struct ieee80211_hw *hw,
			      struct ieee80211_txq *txq, bool force);
static inline void
ieee80211_schedule_txq(struct ieee80211_hw *hw, struct ieee80211_txq *txq)
{
	__ieee80211_schedule_txq(hw, txq, true);
}
static inline void
ieee80211_return_txq(struct ieee80211_hw *hw, struct ieee80211_txq *txq,
		     bool force)
{
	__ieee80211_schedule_txq(hw, txq, force);
}
bool ieee80211_txq_may_transmit(struct ieee80211_hw *hw,
				struct ieee80211_txq *txq);
void ieee80211_txq_get_depth(struct ieee80211_txq *txq,
			     unsigned long *frame_cnt,
			     unsigned long *byte_cnt);
void ieee80211_nan_func_terminated(struct ieee80211_vif *vif,
				   u8 inst_id,
				   enum nl80211_nan_func_term_reason reason,
				   gfp_t gfp);
void ieee80211_nan_func_match(struct ieee80211_vif *vif,
			      struct cfg80211_nan_match_params *match,
			      gfp_t gfp);
void ieee80211_nan_sched_update_done(struct ieee80211_vif *vif);
void ieee80211_nan_cluster_joined(struct ieee80211_vif *vif,
				  const u8 *cluster_id, bool new_cluster,
				  gfp_t gfp);
bool ieee80211_nan_try_evacuate(struct ieee80211_hw *hw,
				struct ieee80211_chanctx_conf *conf);
u32 ieee80211_calc_rx_airtime(struct ieee80211_hw *hw,
			      struct ieee80211_rx_status *status,
			      int len);
u32 ieee80211_calc_tx_airtime(struct ieee80211_hw *hw,
			      struct ieee80211_tx_info *info,
			      int len);
struct sk_buff *ieee80211_get_fils_discovery_tmpl(struct ieee80211_hw *hw,
						  struct ieee80211_vif *vif,
						  unsigned int link_id);
struct sk_buff *
ieee80211_get_unsol_bcast_probe_resp_tmpl(struct ieee80211_hw *hw,
					  struct ieee80211_vif *vif,
					  unsigned int link_id);
void
ieee80211_obss_color_collision_notify(struct ieee80211_vif *vif,
				      u64 color_bitmap, u8 link_id);
int ieee80211_set_active_links(struct ieee80211_vif *vif, u16 active_links);
void ieee80211_set_active_links_async(struct ieee80211_vif *vif,
				      u16 active_links);
void ieee80211_send_teardown_neg_ttlm(struct ieee80211_vif *vif);
bool ieee80211_prepare_rx_omi_bw(struct ieee80211_link_sta *link_sta,
				 enum ieee80211_sta_rx_bandwidth bw);
void ieee80211_finalize_rx_omi_bw(struct ieee80211_link_sta *link_sta);
int ieee80211_emulate_add_chanctx(struct ieee80211_hw *hw,
				  struct ieee80211_chanctx_conf *ctx);
void ieee80211_emulate_remove_chanctx(struct ieee80211_hw *hw,
				      struct ieee80211_chanctx_conf *ctx);
void ieee80211_emulate_change_chanctx(struct ieee80211_hw *hw,
				      struct ieee80211_chanctx_conf *ctx,
				      u32 changed);
int ieee80211_emulate_switch_vif_chanctx(struct ieee80211_hw *hw,
					 struct ieee80211_vif_chanctx_switch *vifs,
					 int n_vifs,
					 enum ieee80211_chanctx_switch_mode mode);
bool ieee80211_vif_nan_started(struct ieee80211_vif *vif);
int ieee80211_encrypt_tx_skb(struct sk_buff *skb);
#endif
/* ==== END mac80211.h ==== */

#endif
