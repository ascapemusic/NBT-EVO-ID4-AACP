/* nbt_wifi: what Linux's rtw89 driver (unchanged) needs from the kernel and mac80211,
 * outside them: one process, one stick, one access point. The <linux/...>, <net/...> and <asm/...> headers rtw88
 * includes are all this file (the build writes them).
 * SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause (as rtw88)
 * Copyright (C) 2026 ghreyy59
 *
 * Locks are empty: rtw88_glue.c runs all of rtw88 under one lock of its own, and its works too (in order, when due).
 * mac80211's types are here only as far as rtw88's headers keep them by value.
 */
#ifndef NBT_RTW89_KCOMPAT_H
#define NBT_RTW89_KCOMPAT_H
#include <limits.h>

#include <errno.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- types ---- */
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
typedef int64_t s64;
typedef u16 __le16;
typedef u32 __le32;
typedef u64 __le64;
typedef u16 __be16;
typedef u32 __be32;
typedef _Bool bool;   /* as the kernel's: any value not 0 is 1 */
#define true 1
#define false 0
typedef unsigned gfp_t;
typedef long long ktime_t;
typedef struct { int counter; } atomic_t;
typedef struct { long long counter; } atomic64_t;
typedef struct { atomic_t refs; } refcount_t;
typedef unsigned short umode_t;
#include <sys/types.h>   /* ssize_t */
typedef unsigned long kernel_ulong_t;
typedef u32 dma_addr_t;
struct rcu_head { void* next; void (*func)(struct rcu_head*); };
typedef struct { int x; } spinlock_t;
typedef struct { int x; } wait_queue_head_t;
struct list_head { struct list_head *next, *prev; };
struct mutex { int x; };
struct work_struct;
typedef void (*work_func_t)(struct work_struct* w);
struct workqueue_struct;
struct work_struct { work_func_t func; struct work_struct* next; long long due; bool pending; struct workqueue_struct* wq; };   /* rtw89_glue.c runs them */
struct delayed_work { struct work_struct work; };
struct completion { int done; };
struct timer_list { int x; };
struct firmware { size_t size; const u8* data; };
struct attribute_group;
struct pci_dev;
struct device { const struct attribute_group** groups; };
struct module;
struct workqueue_struct { int rx; };   /* rx: usb.c's rx queue, the only works run while rtw89 waits for the firmware */
extern struct workqueue_struct rtw88_wq;

/* ---- compiler ---- */
#define __packed __attribute__((packed))
#define __aligned(x) __attribute__((aligned(x)))
#define __maybe_unused __attribute__((unused))
#define __always_unused __attribute__((unused))
#define __must_check
#define __iomem
#define __rcu
#define __init
#define __exit
#define __counted_by(x)
#define __counted_by_le(x)
#define __acquires(x)
#define __force
#define __releases(x)
#define __must_hold(x)
#define __cacheline_aligned
#define __always_inline inline
#define __printf(a, b) __attribute__((format(printf, a, b)))
#define __stringify_1(x) #x
#define __stringify(x) __stringify_1(x)
#define __same_type(a, b) __builtin_types_compatible_p(__typeof__(a), __typeof__(b))
#define BUILD_BUG_ON_ZERO(e) 0
#define KBUILD_MODNAME "rtw89"
#define typecheck(t, x) 1
#define __nonstring
#define fallthrough do {} while (0)
#define likely(x) (x)
#define unlikely(x) (x)
#define READ_ONCE(x) (x)
#define WRITE_ONCE(x, v) ((x) = (v))
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define BUILD_BUG_ON(c) ((void)sizeof(char[1 - 2 * !!(c)]))
#define static_assert(...)
#define EXPORT_SYMBOL(x)
#define EXPORT_SYMBOL_GPL(x)
#define MODULE_AUTHOR(x)
#define MODULE_DESCRIPTION(x)
#define MODULE_LICENSE(x)
#define MODULE_FIRMWARE(x)
#define module_param_named(name, var, type, perm) __typeof__(var)* rtw88_param_##name = &(var)   /* as modprobe's */
#define MODULE_PARM_DESC(...)
#define container_of(p, t, m) ((t*)((char*)(p) - offsetof(t, m)))
#define container_of_const(p, t, m) container_of(p, t, m)
/* linux/overflow.h, stddef.h (no overflow checks: the sizes are rtw89's own) */
#define struct_size(p, m, n) (sizeof(*(p)) + sizeof(*(p)->m) * (size_t)(n))
#define struct_size_t(t, m, n) (sizeof(t) + sizeof(((t*)0)->m[0]) * (size_t)(n))
#define flex_array_size(p, m, n) (sizeof(*(p)->m) * (size_t)(n))
#define DECLARE_FLEX_ARRAY(t, n) struct { struct { } __empty_##n; t n[]; }
#define struct_group(n, ...) union { struct { __VA_ARGS__ }; struct { __VA_ARGS__ } n; }
#define sizeof_field(t, m) sizeof(((t*)0)->m)
#define ERR_PTR(e) ((void*)(long)(e))
#define PTR_ERR(p) ((long)(p))
#define IS_ERR(p) ((unsigned long)(p) >= (unsigned long)-4095)
#define IS_ERR_OR_NULL(p) (!(p) || IS_ERR(p))
#define offsetofend(t, m) (offsetof(t, m) + sizeof(((t*)0)->m))
#undef min   /* QNX's stdlib.h has them too */
#undef max
#define min(a, b) ((a) < (b) ? (a) : (b))
#define max(a, b) ((a) > (b) ? (a) : (b))
#define min_t(t, a, b) ((t)(a) < (t)(b) ? (t)(a) : (t)(b))
#define max_t(t, a, b) ((t)(a) > (t)(b) ? (t)(a) : (t)(b))
#define clamp(v, lo, hi) min(max(v, lo), hi)
#define clamp_t(t, v, lo, hi) min_t(t, max_t(t, v, lo), hi)
#define abs(x) ((x) < 0 ? -(x) : (x))
#define umin(a, b) min(a, b)
#define umax(a, b) max(a, b)
#define ALIGN_DOWN(x, a) ((x) & ~((__typeof__(x))(a) - 1))
#define lower_32_bits(n) ((u32)(n))
#define upper_32_bits(n) ((u32)((u64)(n) >> 32))
#define div_u64(a, b) ((u64)(a) / (u32)(b))
#define DIV_ROUND_DOWN_ULL(a, b) ((unsigned long long)(a) / (b))
#define roundup_u64(x, y) DIV_ROUND_UP((u64)(x), y) * (y)
static __inline u64 div_u64_rem(u64 a, u32 b, u32* r) { *r = (u32)(a % b); return a / b; }
static __inline s32 sign_extend32(u32 v, int idx) { int s = 31 - idx; return (s32)(v << s) >> s; }
#define log2(n) ilog2(n)
#define DIV_ROUND_UP(n, d) (((n) + (d) - 1) / (d))
#define roundup(x, y) ((((x) + ((y) - 1)) / (y)) * (y))
#define IS_ALIGNED(x, a) (((x) & ((a) - 1)) == 0)
#define swap(a, b) do { __typeof__(a) _t = (a); (a) = (b); (b) = _t; } while (0)
#define lockdep_assert_held(l) ((void)0)
#define lockdep_assert_wiphy(w) ((void)0)
#define might_sleep() ((void)0)

/* ---- bits ---- */
#define BITS_PER_LONG (8 * (int)sizeof(long))
#define BIT(n) (1UL << (n))
#define BIT_ULL(n) (1ULL << (n))
#define U64_MAX 0xffffffffffffffffULL
#define S64_MAX 0x7fffffffffffffffLL
#define GENMASK(h, l) (((~0UL) << (l)) & (~0UL >> (BITS_PER_LONG - 1 - (h))))
#define GENMASK_ULL(h, l) (((~0ULL) << (l)) & (~0ULL >> (63 - (h))))
#define BITS_TO_LONGS(n) DIV_ROUND_UP(n, BITS_PER_LONG)
#define DECLARE_BITMAP(name, bits) unsigned long name[BITS_TO_LONGS(bits)]
#define __bf_shf(x) (__builtin_ffsll(x) - 1)
#define FIELD_PREP(m, v) (((__typeof__(m))(v) << __bf_shf(m)) & (m))
#define FIELD_GET(m, v) ((__typeof__(m))(((v) & (m)) >> __bf_shf(m)))
#define FIELD_FIT(m, v) (!((((__typeof__(m))(v)) << __bf_shf(m)) & ~(m)))
#define FIELD_PREP_CONST(m, v) FIELD_PREP(m, v)
#define FIELD_GET_SIGNED(m, v) ((s32)((u32)(((v) & (m)) >> __bf_shf(m)) << (32 - __builtin_popcountll(m))) >> (32 - __builtin_popcountll(m)))
#define field_get(m, v) (((v) & (m)) >> __bf_shf(m))
#define field_prep(m, v) (((v) << __bf_shf(m)) & (m))
#define u16_replace_bits(o, v, m) ((u16)(((o) & ~(m)) | FIELD_PREP(m, v)))
#define u32_replace_bits(o, v, m) ((u32)(((o) & ~(m)) | FIELD_PREP(m, v)))
#define le16p_replace_bits(p, v, m) (*(p) = (u16)((*(p) & ~(m)) | FIELD_PREP(m, v)))
#define u8_encode_bits(v, m) ((u8)FIELD_PREP(m, v))
#define u16_encode_bits(v, m) ((u16)FIELD_PREP(m, v))
#define u32_encode_bits(v, m) ((u32)FIELD_PREP(m, v))
#define le16_encode_bits(v, m) ((__le16)FIELD_PREP(m, v))
#define le32_encode_bits(v, m) ((__le32)FIELD_PREP(m, v))
#define u8_get_bits(v, m) ((u8)FIELD_GET(m, v))
#define u16_get_bits(v, m) ((u16)FIELD_GET(m, v))
#define u32_get_bits(v, m) ((u32)FIELD_GET(m, v))
#define le16_get_bits(v, m) ((u16)FIELD_GET(m, v))
#define le32_get_bits(v, m) ((u32)FIELD_GET(m, v))
#define u32p_replace_bits(p, v, m) (*(p) = (*(p) & ~(u32)(m)) | (u32)FIELD_PREP(m, v))
#define le32p_replace_bits(p, v, m) u32p_replace_bits(p, v, m)
#define u8p_replace_bits(p, v, m) (*(p) = (u8)((*(p) & ~(m)) | FIELD_PREP(m, v)))
static __inline int fls(unsigned x) { return x ? 32 - __builtin_clz(x) : 0; }
static __inline int __ffs(unsigned long x) { return __builtin_ctzl(x); }
static __inline int ilog2(unsigned long x) { return (int)(8 * sizeof(long)) - 1 - __builtin_clzl(x); }
static __inline int hweight32(u32 x) { return __builtin_popcount(x); }
static __inline int hweight8(u8 x) { return __builtin_popcount(x); }
static __inline int hweight16(u16 x) { return __builtin_popcount(x); }
static __inline unsigned long hweight64(u64 x) { return __builtin_popcountll(x); }
static __inline void set_bit(int n, unsigned long* a) { a[n / BITS_PER_LONG] |= 1UL << (n % BITS_PER_LONG); }
static __inline void clear_bit(int n, unsigned long* a) { a[n / BITS_PER_LONG] &= ~(1UL << (n % BITS_PER_LONG)); }
static __inline int test_bit(int n, const unsigned long* a) { return (a[n / BITS_PER_LONG] >> (n % BITS_PER_LONG)) & 1; }
static __inline int test_and_clear_bit(int n, unsigned long* a) { int o = test_bit(n, a); clear_bit(n, a); return o; }
static __inline int test_and_set_bit(int n, unsigned long* a) { int o = test_bit(n, a); set_bit(n, a); return o; }
#define __test_and_set_bit(n, a) test_and_set_bit(n, a)
#define __set_bit(n, a) set_bit(n, a)
#define __clear_bit(n, a) clear_bit(n, a)
#define assign_bit(n, a, v) ((v) ? set_bit(n, a) : clear_bit(n, a))
static __inline void bitmap_fill(unsigned long* a, unsigned n) { unsigned i; for (i = 0; i < n; ++i) set_bit((int)i, a); }
static __inline void bitmap_copy(unsigned long* d, const unsigned long* s, unsigned n) { memcpy(d, s, BITS_TO_LONGS(n) * sizeof(long)); }
static __inline void bitmap_or(unsigned long* d, const unsigned long* a, const unsigned long* b, unsigned n)
{ unsigned i; for (i = 0; i < BITS_TO_LONGS(n); ++i) d[i] = a[i] | b[i]; }
static __inline bool bitmap_empty(const unsigned long* a, unsigned n) { unsigned i; for (i = 0; i < n; ++i) if (test_bit((int)i, a)) return 0; return 1; }
static __inline unsigned bitmap_weight(const unsigned long* a, unsigned n) { unsigned i, w = 0; for (i = 0; i < n; ++i) w += test_bit((int)i, a); return w; }
#define BITS_PER_BYTE 8
#define BITS_TO_BYTES(n) DIV_ROUND_UP(n, BITS_PER_BYTE)
#define for_each_set_bit(b, a, n) for ((b) = find_first_bit(a, n); (b) < (n); (b) = find_next_bit(a, n, (b) + 1))
#define bitmap_zero(a, n) memset(a, 0, BITS_TO_LONGS(n) * sizeof(long))
unsigned long rtw88_find_bit(const unsigned long* a, unsigned long n, unsigned long from, int set);
#define find_first_bit(a, n) rtw88_find_bit(a, n, 0, 1)
#define find_first_zero_bit(a, n) rtw88_find_bit(a, n, 0, 0)
#define find_next_bit(a, n, from) rtw88_find_bit(a, n, from, 1)
#define find_next_zero_bit(a, n, from) rtw88_find_bit(a, n, from, 0)

/* ---- byte order (x86: little endian) ---- */
#ifndef __LITTLE_ENDIAN
#define __LITTLE_ENDIAN 1234
#endif
#ifndef __LITTLE_ENDIAN_BITFIELD
#define __LITTLE_ENDIAN_BITFIELD
#endif
#define cpu_to_le16(x) ((__le16)(x))
#define cpu_to_le32(x) ((__le32)(x))
#define cpu_to_le64(x) ((__le64)(x))
#define le16_to_cpu(x) ((u16)(x))
#define le32_to_cpu(x) ((u32)(x))
#define le64_to_cpu(x) ((u64)(x))
#define le16_to_cpus(p) ((void)0)
#define le32_to_cpus(p) ((void)0)
#define le32_to_cpup(p) (*(const u32*)(p))
#define le16_to_cpup(p) (*(const u16*)(p))
#define le16_add_cpu(p, v) (*(p) += (v))
#define cpu_to_be32(x) __builtin_bswap32(x)
#define be32_to_cpu(x) __builtin_bswap32(x)
#define htons(x) cpu_to_be16(x)
#define ntohs(x) cpu_to_be16(x)
static __inline void put_unaligned_le32(u32 v, void* p) { u8* b = (u8*)p; b[0] = (u8)v; b[1] = (u8)(v >> 8); b[2] = (u8)(v >> 16); b[3] = (u8)(v >> 24); }
static __inline void put_unaligned_le16(u16 v, void* p) { u8* b = (u8*)p; b[0] = (u8)v; b[1] = (u8)(v >> 8); }
#define cpu_to_be16(x) ((u16)((u16)(x) << 8 | (u16)(x) >> 8))
#define be16_to_cpu(x) cpu_to_be16(x)
#define le32_add_cpu(p, v) (*(p) += (v))
static __inline u16 get_unaligned_le16(const void* p) { const u8* b = (const u8*)p; return (u16)(b[0] | b[1] << 8); }
static __inline u32 get_unaligned_le32(const void* p)
{
    const u8* b = (const u8*)p;
    return (u32)b[0] | (u32)b[1] << 8 | (u32)b[2] << 16 | (u32)b[3] << 24;
}

/* ---- time ---- */
void rtw88_udelay(unsigned us);
void rtw88_msleep(unsigned ms);
#define udelay(us) rtw88_udelay(us)
#define ndelay(ns) rtw88_udelay(1)
#define mdelay(ms) rtw88_msleep(ms)
#define msleep(ms) rtw88_msleep(ms)
#define usleep_range(a, b) rtw88_udelay(a)
#define fsleep(us) rtw88_udelay(us)
#define HZ 1000
#define jiffies ((unsigned long)rtw88_ms())
#define msecs_to_jiffies(m) ((unsigned long)(m))
#define usecs_to_jiffies(u) ((unsigned long)((u) + 999) / 1000)
#define time_before(a, b) ((long)((a) - (b)) < 0)
#define time_after(a, b) time_before(b, a)
long long rtw88_ms(void);
long long rtw89_us(void);
#define jiffies_to_msecs(j) ((unsigned)(j))
#define ktime_get() ((ktime_t)rtw89_us() * 1000)
#define ktime_get_boottime_ns() ((u64)rtw89_us() * 1000)
#define ktime_us_delta(a, b) ((s64)((a) - (b)) / 1000)
#define ktime_ms_delta(a, b) ((s64)((a) - (b)) / 1000000)
#define ktime_to_us(t) ((s64)(t) / 1000)
#define ktime_get_ns() ((u64)rtw89_us() * 1000)
/* linux/iopoll.h's read_poll_timeout (poll_timeout_us) */
#define read_poll_timeout(op, val, cond, sleep_us, timeout_us, sleep_before, ...)                                     \
    ({                                                                                                              \
        long long _end = rtw88_ms() + ((timeout_us) + 999) / 1000;                                                  \
        int _r = 0;                                                                                                 \
        if (sleep_before && (sleep_us))                                                                             \
            rtw88_udelay(sleep_us);                                                                                 \
        for (;;) {                                                                                                  \
            (val) = op(__VA_ARGS__);                                                                                \
            if (cond)                                                                                               \
                break;                                                                                              \
            if ((timeout_us) && rtw88_ms() > _end) {                                                                \
                (val) = op(__VA_ARGS__);                                                                            \
                _r = (cond) ? 0 : -ETIMEDOUT;                                                                       \
                break;                                                                                              \
            }                                                                                                       \
            if (sleep_us)                                                                                           \
                rtw88_udelay(sleep_us);                                                                             \
        }                                                                                                           \
        _r;                                                                                                         \
    })
/* linux/iopoll.h's poll_timeout_us_atomic: its budget counts the delays only (and 1 ns a round), not the time op
 * takes (a USB register read here) */
#define read_poll_timeout_atomic(op, val, cond, delay_us, timeout_us, delay_before, ...)                            \
    ({                                                                                                              \
        long long _left = (long long)(timeout_us) * 1000;                                                           \
        int _r;                                                                                                     \
        if ((delay_before) && (delay_us)) {                                                                         \
            rtw88_udelay(delay_us);                                                                                 \
            _left -= (delay_us) * 1000LL;                                                                           \
        }                                                                                                           \
        for (;;) {                                                                                                  \
            const int _expired = (timeout_us) && _left < 0;                                                         \
            (val) = op(__VA_ARGS__);                                                                                \
            if (cond) {                                                                                             \
                _r = 0;                                                                                             \
                break;                                                                                              \
            }                                                                                                       \
            if (_expired) {                                                                                         \
                _r = -ETIMEDOUT;                                                                                    \
                break;                                                                                              \
            }                                                                                                       \
            if (delay_us)                                                                                           \
                rtw88_udelay(delay_us);                                                                             \
            _left -= (delay_us) * 1000LL + 1;                                                                       \
        }                                                                                                           \
        _r;                                                                                                         \
    })

/* ---- logs ---- */
void rtw88_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
#define dev_err(d, ...) rtw88_log(__VA_ARGS__)
#define dev_warn(d, ...) rtw88_log(__VA_ARGS__)
#define dev_info(d, ...) rtw88_log(__VA_ARGS__)
#define dev_dbg(d, ...) ((void)0)
#define pr_err(...) rtw88_log(__VA_ARGS__)
#define pr_warn(...) rtw88_log(__VA_ARGS__)
#define pr_info(...) rtw88_log(__VA_ARGS__)
#define dev_info_once(d, ...) rtw88_log(__VA_ARGS__)
#define dev_err_once(d, ...) rtw88_log(__VA_ARGS__)
#define dev_warn_once(d, ...) rtw88_log(__VA_ARGS__)
#define dev_err_ratelimited(d, ...) rtw88_log(__VA_ARGS__)
#define dev_warn_ratelimited(d, ...) rtw88_log(__VA_ARGS__)
#define dev_info_ratelimited(d, ...) rtw88_log(__VA_ARGS__)
#define pr_debug(...) ((void)0)
#define str_on_off(v) ((v) ? "on" : "off")
#define str_yes_no(v) ((v) ? "yes" : "no")
#define str_enable_disable(v) ((v) ? "enable" : "disable")
#define str_read_write(v) ((v) ? "read" : "write")
#define str_enabled_disabled(v) ((v) ? "enabled" : "disabled")
#define scnprintf(b, n, ...) ({ int _n = snprintf(b, n, __VA_ARGS__); _n < 0 ? 0 : (size_t)_n >= (size_t)(n) ? (int)(n) - 1 : _n; })
#define sysfs_emit(b, ...) sprintf(b, __VA_ARGS__)
#define print_hex_dump_bytes(p, t, b, n) ((void)(b), (void)(n))
#define WARN_ON(c) ({ int _w = !!(c); _w; })
#define WARN_ON_ONCE(c) WARN_ON(c)
#define WARN(c, ...) WARN_ON(c)
#define WARN_ONCE(c, ...) WARN_ON(c)

/* ---- memory, locks, work: one thread ---- */
#define GFP_KERNEL 0
#define GFP_ATOMIC 0
#define kmalloc(n, f) malloc(n)
#define kzalloc(n, f) calloc(1, n)
#define kcalloc(n, s, f) calloc(n, s)
#define kmemdup(p, n, f) memcpy(malloc(n), p, n)
#define kfree(p) free((void*)(p))
/* Linux 7.x: kmalloc_obj(VAR[, gfp]) and friends allocate for the type of VAR */
#define kmalloc_obj(v, ...) ((__typeof__(v)*)malloc(sizeof(v)))
#define kzalloc_obj(v, ...) ((__typeof__(v)*)calloc(1, sizeof(v)))
#define kzalloc_objs(v, n, ...) ((__typeof__(v)*)calloc(n, sizeof(v)))
#define kmalloc_objs(v, n, ...) ((__typeof__(v)*)calloc(n, sizeof(v)))
#define kzalloc_flex(v, m, n, ...) ((__typeof__(v)*)calloc(1, sizeof(v) + sizeof((v).m[0]) * (size_t)(n)))
#define devm_kzalloc_obj(d, v, ...) kzalloc_obj(v)
#define devm_kzalloc_objs(d, v, n, ...) kzalloc_objs(v, n)
#define devm_kzalloc_flex(d, v, m, n, ...) kzalloc_flex(v, m, n)
#define devm_kzalloc(d, n, f) calloc(1, n)
#define devm_kfree(d, p) free(p)
#define kfree_rcu(p, m) free(p)
#define kvfree(p) free(p)
#define kvzalloc(n, f) calloc(1, n)
#define krealloc(p, n, f) realloc(p, n)
#define memchr_inv(p, c, n) rtw89_memchr_inv(p, c, n)
static __inline void* rtw89_memchr_inv(const void* p, int c, size_t n) { const u8* b = (const u8*)p; size_t i; for (i = 0; i < n; ++i) if (b[i] != (u8)c) return (void*)(b + i); return 0; }
#define vmalloc(n) malloc(n)
#define vzalloc(n) calloc(1, n)
#define vfree(p) free(p)
#define mutex_lock(m) ((void)0)
#define mutex_unlock(m) ((void)0)
#define mutex_init(m) ((void)0)
#define spin_lock_init(l) ((void)0)
#define spin_lock(l) ((void)0)
#define spin_unlock(l) ((void)0)
#define spin_lock_bh(l) ((void)0)
#define spin_unlock_bh(l) ((void)0)
#define spin_lock_irqsave(l, f) ((void)(f))
#define spin_unlock_irqrestore(l, f) ((void)(f))
#define spin_lock_irq(l) ((void)0)
#define spin_unlock_irq(l) ((void)0)
#define local_bh_disable() ((void)0)
#define local_bh_enable() ((void)0)
#define synchronize_rcu() ((void)0)
#define synchronize_net() ((void)0)
/* linux/rcupdate.h: one thread at a time in rtw89 (rtw89_glue.c's lock) */
#define rcu_dereference(p) (p)
#define rcu_dereference_protected(p, c) (p)
#define rcu_access_pointer(p) (p)
#define rcu_assign_pointer(p, v) ((p) = (v))
#define RCU_INIT_POINTER(p, v) ((p) = (v))
#define rcu_dereference_check(p, c) (p)
#define wiphy_dereference(w, p) (p)
/* linux/cleanup.h's guard() and scoped_guard() for rcu and spinlocks: all empty here */
#define guard(name) rtw89_guard_##name
#define rtw89_guard_rcu() do {} while (0)
#define scoped_guard(name, ...) for (int _sg = 1; _sg; _sg = 0)
#define refcount_set(r, v) ((r)->refs.counter = (v))
#define refcount_read(r) ((r)->refs.counter)
#define refcount_inc(r) (++(r)->refs.counter)
#define refcount_dec_and_test(r) (--(r)->refs.counter == 0)
#define refcount_inc_not_zero(r) ((r)->refs.counter ? ++(r)->refs.counter : 0)
#define atomic_dec(a) (--(a)->counter)
#define atomic_dec_return(a) (--(a)->counter)
#define atomic_add(v, a) ((a)->counter += (v))
#define atomic_cmpxchg(a, o, n) ({ int _o = (a)->counter; if (_o == (o)) (a)->counter = (n); _o; })
#define atomic64_inc_return(a) (++(a)->counter)
#define atomic64_set(a, v) ((a)->counter = (v))
#define atomic64_read(a) ((a)->counter)
#define rcu_read_lock() ((void)0)
#define rcu_read_unlock() ((void)0)
#define INIT_LIST_HEAD(h) ((h)->next = (h)->prev = (h))
#define init_completion(c) ((c)->done = 0)
#define reinit_completion(c) ((c)->done = 0)
#define complete(c) ((c)->done = 1)
#define complete_all(c) ((c)->done = 1)
#define wait_for_completion(c) ((void)(c)->done)   /* the firmware is there before rtw89 waits (request_firmware_nowait) */
#define completion_done(c) ((c)->done != 0)
#define mutex_destroy(m) ((void)0)
#define init_waitqueue_head(q) ((void)0)
#define atomic_inc_return(a) (++(a)->counter)
#define devm_kmemdup(d, p, n, f) kmemdup(p, n, f)
#define devm_kmemdup_array(d, p, n, s, f) kmemdup(p, (n) * (s), f)
#define dev_coredumpv(d, p, n, f) vfree(p)
#define u64_encode_bits(v, m) ((u64)FIELD_PREP(m, (u64)(v)))
#define round_jiffies_relative(j) (j)
/* the purge timer of tx reports: no frame asks for a report (IEEE80211_TX_CTL_REQ_TX_STATUS) */
#define timer_setup(t, f, flags) ((void)0)
#define mod_timer(t, e) 0
#define timer_delete_sync(t) 0
/* linux/workqueue.h: one queue, works run in order by rtw88_run_works() */
#define alloc_workqueue(name, ...) rtw89_alloc_wq(name)
#define alloc_ordered_workqueue(name, ...) rtw89_alloc_wq(name)
#define create_singlethread_workqueue(n) (&rtw88_wq)
#define destroy_workqueue(q) ((void)0)
#define INIT_WORK(w, f) ((w)->func = (f), (w)->pending = 0)
#define INIT_DELAYED_WORK(d, f) INIT_WORK(&(d)->work, f)
void rtw88_queue_work(struct work_struct* w, unsigned long delay_ms);
bool rtw88_cancel_work(struct work_struct* w);
#define queue_work(q, w) ((w)->wq = (q), rtw88_queue_work(w, 0), true)
#define schedule_work(w) (rtw88_queue_work(w, 0), true)
#define queue_delayed_work(q, d, t) (rtw88_queue_work(&(d)->work, t), true)
#define schedule_delayed_work(d, t) (rtw88_queue_work(&(d)->work, t), true)
#define mod_delayed_work(q, d, t) (rtw88_cancel_work(&(d)->work), rtw88_queue_work(&(d)->work, t), true)
#define cancel_delayed_work(d) rtw88_cancel_work(&(d)->work)
#define cancel_work(w) rtw88_cancel_work(w)
#define flush_work(w) ((void)0)
#define flush_delayed_work(d) ((void)0)
#define flush_workqueue(q) ((void)0)
#define drain_workqueue(q) ((void)0)
#define delayed_work_pending(d) ((d)->work.pending)
#define work_pending(w) ((w)->pending)
struct workqueue_struct* rtw89_alloc_wq(const char* name);
#define cancel_work_sync(w) rtw88_cancel_work(w)
#define cancel_delayed_work_sync(d) rtw88_cancel_work(&(d)->work)
#define to_delayed_work(w) container_of(w, struct delayed_work, work)
/* linux/firmware.h: the file nbt_wifi loaded */
int request_firmware(const struct firmware** fw, const char* name, struct device* dev);
#define firmware_request_nowarn(fw, name, dev) request_firmware(fw, name, dev)
int request_firmware_nowait(struct module* m, bool uevent, const char* name, struct device* dev, gfp_t gfp, void* ctx,
                            void (*cont)(const struct firmware* fw, void* ctx));
#define release_firmware(fw) ((void)0)
#define THIS_MODULE NULL
#define atomic_read(a) ((a)->counter)
#define atomic_set(a, v) ((a)->counter = (v))
#define atomic_inc(a) (++(a)->counter)

/* ---- linux/usb.h: the one stick, over nbt_wifi's wifi_usb.h (rtw88_glue.c). Endpoints as rtw88's usb.c reads them:
 * bulk out 1..n in descriptor order (wusb_out's index + 1), bulk in 1 ---- */
enum usb_device_speed { USB_SPEED_UNKNOWN, USB_SPEED_LOW, USB_SPEED_FULL, USB_SPEED_HIGH, USB_SPEED_WIRELESS,
                        USB_SPEED_SUPER, USB_SPEED_SUPER_PLUS };
enum usb_device_state { USB_STATE_NOTATTACHED };
struct usb_device { enum usb_device_speed speed; enum usb_device_state state; };
struct usb_anchor { int x; };
#define init_usb_anchor(a) ((void)0)
#define usb_anchor_urb(u, a) ((void)0)   /* bulk-out urbs end inside usb_submit_urb() */
#define usb_unanchor_urb(u) ((void)0)
#define usb_kill_anchored_urbs(a) ((void)0)
struct usb_interface;
struct usb_device_id;
struct usb_driver { const char* name; const struct usb_device_id* id_table;
                    int (*probe)(struct usb_interface* i, const struct usb_device_id* id);
                    void (*disconnect)(struct usb_interface* i); };
#define MODULE_DEVICE_TABLE(t, n)
/* the chip file's (static) usb_driver for rtw89_glue.c: probe() with its default driver_info */
#define module_usb_driver(d) const struct usb_driver* rtw89_usb_driver_##d(void); const struct usb_driver* rtw89_usb_driver_##d(void) { return &d; }
#define USB_DEVICE_AND_INTERFACE_INFO(v, p, c, s, pr) .idVendor = (v), .idProduct = (p)
#define USB_DEVICE(v, p) .idVendor = (v), .idProduct = (p)
#define USB_CLASS_VENDOR_SPEC 0xff
struct usb_endpoint_descriptor { u8 bEndpointAddress, bmAttributes; };
struct usb_host_endpoint { struct usb_endpoint_descriptor desc; };
struct usb_interface_descriptor { u8 bNumEndpoints; };
struct usb_host_interface { struct usb_interface_descriptor desc; struct usb_host_endpoint* endpoint; };
struct usb_interface { struct usb_host_interface* altsetting; struct device dev; struct usb_device* udev; void* data; };
struct usb_device_id { u16 idVendor, idProduct; kernel_ulong_t driver_info; };
struct urb;
typedef void (*usb_complete_t)(struct urb* urb);
struct urb { struct usb_device* dev; unsigned pipe; void* transfer_buffer; u32 transfer_buffer_length, actual_length,
             transfer_flags; int status; void* context; usb_complete_t complete; struct urb* next; };
#define URB_ZERO_PACKET 0x0040
#define USB_DIR_IN 0x80
#define usb_sndctrlpipe(d, ep) 0u
#define usb_rcvctrlpipe(d, ep) (unsigned)USB_DIR_IN
#define usb_sndbulkpipe(d, ep) (unsigned)(ep)
#define usb_rcvbulkpipe(d, ep) (unsigned)(USB_DIR_IN | (ep))
#define usb_endpoint_num(e) ((e)->bEndpointAddress & 0x0f)
#define usb_endpoint_dir_in(e) (((e)->bEndpointAddress & USB_DIR_IN) != 0)
#define usb_endpoint_dir_out(e) (((e)->bEndpointAddress & USB_DIR_IN) == 0)
#define usb_endpoint_xfer_bulk(e) (((e)->bmAttributes & 3) == 2)
#define usb_endpoint_xfer_int(e) (((e)->bmAttributes & 3) == 3)
#define interface_to_usbdev(i) ((i)->udev)
#define usb_set_intfdata(i, p) ((i)->data = (p))
#define usb_get_intfdata(i) ((i)->data)
#define usb_alloc_urb(n, f) ((struct urb*)calloc(1, sizeof(struct urb)))
#define usb_free_urb(u) free(u)
#define usb_fill_bulk_urb(u, d, p, b, n, cb, ctx)                                                                         ((u)->dev = (d), (u)->pipe = (p), (u)->transfer_buffer = (b), (u)->transfer_buffer_length = (n),                    (u)->complete = (cb), (u)->context = (ctx))
#define usb_reset_device(d) 0   /* the stick stays as it is when nbt_wifi stops; the next start powers it on again */
int usb_control_msg(struct usb_device* d, unsigned pipe, u8 request, u8 type, u16 value, u16 index, void* data, u16 size,
                    int timeout_ms);
int usb_submit_urb(struct urb* u, gfp_t f);
void usb_kill_urb(struct urb* u);
#define dev_dbg_ratelimited(d, ...) ((void)0)
#define ALIGN(x, a) (((x) + (a) - 1) & ~((__typeof__(x))(a) - 1))
#define round_up(x, y) ALIGN(x, y)

/* print_hex_dump(): only under rtw88's efuse debug switch, which is off (RTL8812AU, RTL8814AU) */
#define KERN_INFO ""
#define DUMP_PREFIX_OFFSET 2
#define print_hex_dump(level, prefix, type, rowsize, groupsize, buf, len, ascii) ((void)(buf), (void)(len))
/* include/linux/math.h, bitops.h, printk.h as the kernel has them (RTL8812AU, RTL8814AU, RTL8822CU) */
#define abs_diff(a, b) ((a) > (b) ? (a) - (b) : (b) - (a))
#define DIV_ROUND_CLOSEST(x, d) ((((x) > 0) == ((d) > 0)) ? (((x) + ((d) / 2)) / (d)) : (((x) - ((d) / 2)) / (d)))
#define __fls(x) ((unsigned long)(BITS_PER_LONG - 1 - __builtin_clzl((unsigned long)(x))))
#define pr_err_once(...) do { static int once_; if (!once_) { once_ = 1; pr_err(__VA_ARGS__); } } while (0)
/* sysfs (usb.c's serial number and uuid files): kept, never shown */
struct attribute { const char* name; };
struct kobject { int x; };
struct device_attribute { struct attribute attr; };
struct attribute_group { const char* name; struct attribute** attrs; umode_t (*is_visible)(struct kobject* k, struct attribute* a, int n); };
#define DEVICE_ATTR_RO(n) struct device_attribute dev_attr_##n = { { #n } }
#define DEFINE_SIMPLE_SYSFS_GROUP_VISIBLE(n) static umode_t n##_attr_visible(struct kobject* k, struct attribute* a, int i) \
    { (void)a; (void)i; return n##_group_visible(k) ? 0444 : 0; }
#define SYSFS_GROUP_VISIBLE(n) n##_attr_visible
#define __ATTRIBUTE_GROUPS(n) static const struct attribute_group* n##_groups[] = {&n##_group, 0}
#define kobj_to_dev(k) ((struct device*)(k))
#define device_set_wakeup_enable(d, e) 0
/* linux/dmi.h, acpi: no PC firmware tables on the head unit */
struct dmi_system_id { const char* ident; const void* matches; void* driver_data; };
#define dmi_first_match(l) ((const struct dmi_system_id*)0)
#define DMI_MATCH(a, b) {}
#define DMI_SYS_VENDOR 0
#define DMI_PRODUCT_NAME 0
#define DMI_BOARD_VENDOR 0
#define DMI_BOARD_NAME 0
#define DMI_PRODUCT_VERSION 0
/* linux/sort.h */
void sort(void* base, size_t num, size_t size, int (*cmp)(const void*, const void*), void (*swp)(void*, void*, int));
/* linux/random.h */
#define get_random_u32() ((u32)rand())
#define get_random_u8() ((u8)rand())
/* linux/netdevice.h's NAPI: rtw89 delivers straight to mac80211 when no poll is scheduled (USB) */
struct net_device { int x; };
struct napi_struct { int (*poll)(struct napi_struct* n, int budget); };
#define alloc_netdev_dummy(n) ((struct net_device*)calloc(1, sizeof(struct net_device)))
#define free_netdev(d) free(d)
#define netif_napi_add(d, n, p) ((n)->poll = (p))
#define netif_napi_del(n) ((void)0)
#define napi_enable(n) ((void)0)
#define napi_disable(n) ((void)0)
#define napi_synchronize(n) ((void)0)
#define napi_schedule(n) ((void)0)
#define napi_is_scheduled(n) 0
#define napi_complete_done(n, w) 1
#define napi_gro_receive(n, s) ((void)0)
#define NAPI_POLL_WEIGHT 64
/* ip.h, udp.h (the wake-on-LAN and packet notify paths: never taken here) */
struct iphdr { u8 ihl_version, tos; __be16 tot_len, id, frag_off; u8 ttl, protocol; u16 check; __be32 saddr, daddr; };
struct udphdr { __be16 source, dest, len, check; };
#define ip_hdr(s) ((struct iphdr*)(s)->data)
#define udp_hdr(s) ((struct udphdr*)(s)->data)
#define IPPROTO_UDP 17
#define IPPROTO_ICMP 1
#define IPPROTO_TCP 6
#define ETH_P_IP 0x0800
#define ETH_P_ARP 0x0806
/* acpi: no ACPI tables on the head unit (every call fails, as on a PC without the methods) */
typedef void* acpi_handle;
typedef u32 acpi_status;
typedef char* acpi_string;
typedef u64 acpi_size;
#define AE_OK 0
#define AE_NOT_FOUND 5
#define ACPI_FAILURE(s) ((s) != AE_OK)
#define ACPI_SUCCESS(s) ((s) == AE_OK)
#define ACPI_HANDLE(d) ((acpi_handle)0)
#define ACPI_ALLOCATE_BUFFER ((acpi_size)-1)
#define ACPI_TYPE_INTEGER 1
#define ACPI_TYPE_STRING 2
#define ACPI_TYPE_BUFFER 3
#define ACPI_TYPE_PACKAGE 4
union acpi_object { u32 type; struct { u32 type; u64 value; } integer; struct { u32 type; u32 length; u8* pointer; } buffer;
                    struct { u32 type; u32 count; union acpi_object* elements; } package; };
struct acpi_buffer { acpi_size length; void* pointer; };
struct acpi_object_list { u32 count; union acpi_object* pointer; };
#define ACPI_FREE(p) free(p)
#define acpi_evaluate_dsm(h, guid, rev, func, argv4) ((union acpi_object*)0)
#define acpi_get_handle(parent, path, ret) ((acpi_status)AE_NOT_FOUND)
#define acpi_evaluate_object(h, path, args, buf) ((acpi_status)AE_NOT_FOUND)
/* linux/uuid.h */
typedef struct { u8 b[16]; } guid_t;
#define GUID_INIT(a, b, c, d0, d1, d2, d3, d4, d5, d6, d7) {{ (a) & 0xff, ((a) >> 8) & 0xff, ((a) >> 16) & 0xff, ((a) >> 24) & 0xff, (b) & 0xff, ((b) >> 8) & 0xff, (c) & 0xff, ((c) >> 8) & 0xff, d0, d1, d2, d3, d4, d5, d6, d7 }}
#include "kcompat_mac80211.h"

#endif
