/* nbt_wifi: what Linux 7.4's mt76 (MediaTek, USB; unchanged) needs from the
 * kernel, outside it: one process, one stick, one access point (2026-12-21). Modelled on upstream's
 * rtw88 kcompat.h (ghreyy59), written again for mt76. Every <linux/...>, <net/...>, <asm/...>, <trace/...> header mt76
 * includes is this file (stub/). The functions are in mt76_glue.c.
 * SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause-Clear (as mt76)
 *
 * One big lock (mt76_glue.c) around everything mt76 runs. Spinlocks are empty under it; mutexes are real (a waiter lets
 * the big lock go); a wait for an event (wait_event_timeout, a completion) reads the stick's bulk-in pipes itself while
 * it waits (mt76k_pump), as mt76's MCU answers arrive there. Works, delayed works, timers, tasklets, NAPI polls and
 * mt76's worker threads run in order when due, in mt76k_run(), at the end of every entry and while waiting.
 * jiffies (ms, HZ 1000) is a variable the glue keeps current.
 */
#ifndef NBT_MT76_KCOMPAT_H
#define NBT_MT76_KCOMPAT_H
#pragma GCC system_header   /* the glue is built with every warning; this shim follows Linux's style */

#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <sys/types.h>
#include <strings.h>

/* ---- types ---- */
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
typedef int64_t s64;
typedef u8 __u8;
typedef u16 __u16;
typedef u32 __u32;
typedef u64 __u64;
typedef s8 __s8;
typedef s16 __s16;
typedef s32 __s32;
typedef s64 __s64;
typedef u16 __le16;
typedef u32 __le32;
typedef u64 __le64;
typedef u16 __be16;
typedef u32 __be32;
typedef u64 __be64;
typedef u16 __sum16;
typedef _Bool bool;
#define true 1
#define false 0
typedef unsigned gfp_t;
typedef long long ktime_t;
typedef u32 dma_addr_t;
typedef u32 phys_addr_t;
typedef unsigned long kernel_ulong_t;
typedef long long loff_t_k;
typedef int irqreturn_t;
#define IRQ_NONE 0
#define IRQ_HANDLED 1
typedef struct { int counter; } atomic_t;
typedef struct { long long counter; } atomic64_t;
typedef struct { atomic_t refs; } refcount_t;
typedef struct { int x; } spinlock_t;
typedef struct { int x; } rwlock_t;
typedef struct { int x; } seqlock_t;
typedef struct { int x; } wait_queue_head_t;
typedef struct { int x; } cpumask_t;

/* ---- compiler ---- */
#define __packed __attribute__((packed))
#define __aligned(x) __attribute__((aligned(x)))
#define __maybe_unused __attribute__((unused))
#define __always_unused __attribute__((unused))
#define __used __attribute__((used))
#define __always_inline inline
#define noinline __attribute__((noinline))
#define __cold
#define __printf(a, b) __attribute__((format(printf, a, b)))
#define __must_check
#define __iomem
#define __rcu
#define __user
#define __force
#define __bitwise
#define __init
#define __exit
#define __initdata
#define __read_mostly
#define __ro_after_init
#define __counted_by(x)
#define __counted_by_le(x)
#define __nonstring
#define __acquires(x)
#define __releases(x)
#define __must_hold(x)
#define __cond_acquires(x)
#define __randomize_layout
#define ____cacheline_aligned
#define ____cacheline_aligned_in_smp
#define __cacheline_aligned
#define __free(f)
#define fallthrough do {} while (0)
#define likely(x) __builtin_expect(!!(x), 1)
#define unlikely(x) __builtin_expect(!!(x), 0)
#define barrier() __asm__ __volatile__("" ::: "memory")
#define mb() __sync_synchronize()
#define rmb() __sync_synchronize()
#define wmb() __sync_synchronize()
#define smp_mb() __sync_synchronize()
#define smp_rmb() __sync_synchronize()
#define smp_wmb() __sync_synchronize()
#define smp_mb__before_atomic() __sync_synchronize()
#define smp_mb__after_atomic() __sync_synchronize()
#define dma_wmb() __sync_synchronize()
#define dma_rmb() __sync_synchronize()
#define READ_ONCE(x) (*(volatile __typeof__(x)*)&(x))
#define WRITE_ONCE(x, v) (*(volatile __typeof__(x)*)&(x) = (v))
#define smp_store_release(p, v) WRITE_ONCE(*(p), v)
#define smp_load_acquire(p) READ_ONCE(*(p))
#define ACCESS_ONCE(x) READ_ONCE(x)
#define IS_ENABLED(option) 0
#define IS_REACHABLE(option) 0
#define IS_BUILTIN(option) 0
#define IS_MODULE(option) 0
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define BUILD_BUG_ON(c) ((void)sizeof(char[1 - 2 * !!(c)]))
#define BUILD_BUG_ON_ZERO(c) 0
#define BUILD_BUG() ((void)0)
#define static_assert(...)
#define __same_type(a, b) __builtin_types_compatible_p(__typeof__(a), __typeof__(b))
#define container_of(p, t, m) ((t*)((char*)(p) - offsetof(t, m)))
#define container_of_const(p, t, m) container_of(p, t, m)
#define offsetofend(t, m) (offsetof(t, m) + sizeof(((t*)0)->m))
#define sizeof_field(t, m) sizeof(((t*)0)->m)
#define typeof_member(t, m) __typeof__(((t*)0)->m)
#define struct_size(p, m, n) (sizeof(*(p)) + sizeof(*(p)->m) * (size_t)(n))
#define struct_size_t(t, m, n) (sizeof(t) + sizeof(((t*)0)->m[0]) * (size_t)(n))
#define flex_array_size(p, m, n) (sizeof(*(p)->m) * (size_t)(n))
#define array_size(a, b) ((size_t)(a) * (size_t)(b))
#define size_add(a, b) ((size_t)(a) + (size_t)(b))
#define size_mul(a, b) ((size_t)(a) * (size_t)(b))
#define DECLARE_FLEX_ARRAY(t, n) t n[0]
#define __DECLARE_FLEX_ARRAY(t, n) t n[0]
/* include/linux/stddef.h's struct_group: the members, and the same members as one named struct (gcc 4.4: an anonymous
 * union of an anonymous struct and a named one) */
/* (the zero-length member first: gcc 4.4 counts an anonymous union as no member, and a flexible array after only
 * a struct_group would be refused) */
#define struct_group(NAME, ...) char mt76k_sg_##NAME[0]; union { struct { __VA_ARGS__ }; struct { __VA_ARGS__ } NAME; }
#define struct_group_tagged(TAG, NAME, ...) char mt76k_sg_##NAME[0]; union { struct { __VA_ARGS__ }; struct TAG { __VA_ARGS__ } NAME; }
#define struct_group_attr(NAME, ATTRS, ...) char mt76k_sg_##NAME[0]; union { struct { __VA_ARGS__ } ATTRS; struct { __VA_ARGS__ } ATTRS NAME; }
#define EXPORT_SYMBOL(x)
#define EXPORT_SYMBOL_GPL(x)
#define EXPORT_SYMBOL_NS_GPL(x, ns)
#define MODULE_AUTHOR(x)
#define MODULE_DESCRIPTION(x)
#define MODULE_LICENSE(x)
#define MODULE_FIRMWARE(x)
#define MODULE_DEVICE_TABLE(t, n)
#define MODULE_IMPORT_NS(x)
#define MODULE_PARM_DESC(...)
#define module_param(name, type, perm)
#define module_param_named(name, var, type, perm)
#define module_usb_driver(d)
#define module_init(f)
#define module_exit(f)
#define THIS_MODULE NULL
#define KBUILD_MODNAME "mt76"
struct module;
#define lockdep_assert_held(l) ((void)0)
#define lockdep_assert_not_held(l) ((void)0)
#define lockdep_is_held(l) 1
#define lockdep_assert_wiphy(w) ((void)0)
#define might_sleep() ((void)0)
#define cond_resched() ((void)0)
#define local_bh_disable() ((void)0)
#define local_bh_enable() ((void)0)
#define preempt_disable() ((void)0)
#define preempt_enable() ((void)0)
#define in_interrupt() 0
#define in_task() 1
#define unreachable() __builtin_unreachable()

/* ---- numbers ---- */
#define U8_MAX 0xff
#define S8_MAX 127
#define S8_MIN (-128)
#define U16_MAX 0xffff
#define S16_MAX 32767
#define S16_MIN (-32768)
#define U32_MAX 0xffffffffu
#define S32_MAX 0x7fffffff
#define S32_MIN (-S32_MAX - 1)
#define U64_MAX 0xffffffffffffffffULL
#define S64_MAX 0x7fffffffffffffffLL
#undef min   /* QNX's stdlib.h has them too */
#undef max
#define min(a, b) ({ __typeof__(a) _a = (a); __typeof__(b) _b = (b); _a < _b ? _a : _b; })
#define max(a, b) ({ __typeof__(a) _a = (a); __typeof__(b) _b = (b); _a > _b ? _a : _b; })
#define min_t(t, a, b) ({ t _a = (t)(a); t _b = (t)(b); _a < _b ? _a : _b; })
#define max_t(t, a, b) ({ t _a = (t)(a); t _b = (t)(b); _a > _b ? _a : _b; })
#define umin(a, b) min_t(unsigned long long, a, b)
#define umax(a, b) max_t(unsigned long long, a, b)
#define min3(a, b, c) min(min(a, b), c)
#define max3(a, b, c) max(max(a, b), c)
#define min_not_zero(a, b) ({ __typeof__(a) _a = (a); __typeof__(b) _b = (b); _a == 0 ? _b : (_b == 0 ? _a : min(_a, _b)); })
#define clamp(v, lo, hi) min(max(v, lo), hi)
#define clamp_t(t, v, lo, hi) min_t(t, max_t(t, v, lo), hi)
#define clamp_val(v, lo, hi) clamp_t(__typeof__(v), v, lo, hi)
#undef abs
#define abs(x) ({ __typeof__(x) _x = (x); _x < 0 ? -_x : _x; })
#define abs_diff(a, b) ((a) > (b) ? (a) - (b) : (b) - (a))
#define DIV_ROUND_UP(n, d) (((n) + (d) - 1) / (d))
#define DIV_ROUND_UP_ULL(n, d) DIV_ROUND_UP((unsigned long long)(n), d)
#define DIV_ROUND_CLOSEST(x, d) ((((x) > 0) == ((d) > 0)) ? (((x) + ((d) / 2)) / (d)) : (((x) - ((d) / 2)) / (d)))
#define DIV_ROUND_CLOSEST_ULL(x, d) (((unsigned long long)(x) + (d) / 2) / (d))
#define div_u64(a, b) ((u64)(a) / (u32)(b))
#define div_s64(a, b) ((s64)(a) / (s32)(b))
#define div64_u64(a, b) ((u64)(a) / (u64)(b))
#define do_div(n, base) ({ u32 _r = (u32)((n) % (base)); (n) /= (base); _r; })
#define mult_frac(x, n, d) ((x) / (d) * (n) + ((x) % (d)) * (n) / (d))
#define roundup(x, y) ((((x) + ((y) - 1)) / (y)) * (y))
#define rounddown(x, y) ((x) - ((x) % (y)))
#define ALIGN(x, a) (((x) + (a) - 1) & ~((__typeof__(x))(a) - 1))
#define ALIGN_DOWN(x, a) ((x) & ~((__typeof__(x))(a) - 1))
#define PTR_ALIGN(p, a) ((__typeof__(p))ALIGN((unsigned long)(p), (a)))
#define round_up(x, y) ALIGN(x, y)
#define round_down(x, y) ALIGN_DOWN(x, y)
#define IS_ALIGNED(x, a) (((x) & ((__typeof__(x))(a) - 1)) == 0)
#define swap(a, b) do { __typeof__(a) _t = (a); (a) = (b); (b) = _t; } while (0)
#define upper_32_bits(n) ((u32)(((u64)(n)) >> 32))
#define lower_32_bits(n) ((u32)(n))
#define upper_16_bits(n) ((u16)((n) >> 16))
#define lower_16_bits(n) ((u16)((n) & 0xffff))
static inline s32 sign_extend32(u32 v, int index) { u8 s = 31 - index; return (s32)(v << s) >> s; }
#define check_add_overflow(a, b, d) ({ *(d) = (a) + (b); 0; })
#define check_mul_overflow(a, b, d) ({ *(d) = (a) * (b); 0; })

/* ---- bits ---- */
#define BITS_PER_LONG (8 * (int)sizeof(long))
#define BITS_PER_BYTE 8
#define BIT(n) (1UL << (n))
#define BIT_ULL(n) (1ULL << (n))
#define BIT_U8(n) ((u8)BIT(n))
#define BIT_U16(n) ((u16)BIT(n))
#define BIT_U32(n) ((u32)BIT(n))
#define BIT_MASK(n) (1UL << ((n) % BITS_PER_LONG))
#define BIT_WORD(n) ((n) / BITS_PER_LONG)
#define GENMASK(h, l) (((~0UL) << (l)) & (~0UL >> (BITS_PER_LONG - 1 - (h))))
#define GENMASK_ULL(h, l) (((~0ULL) << (l)) & (~0ULL >> (63 - (h))))
#define GENMASK_U8(h, l) ((u8)GENMASK(h, l))
#define GENMASK_U16(h, l) ((u16)GENMASK(h, l))
#define GENMASK_U32(h, l) ((u32)GENMASK(h, l))
#define BITS_TO_LONGS(n) DIV_ROUND_UP(n, BITS_PER_LONG)
#define BITS_TO_U32(n) DIV_ROUND_UP(n, 32)
#define DECLARE_BITMAP(name, bits) unsigned long name[BITS_TO_LONGS(bits)]
#define __bf_shf(x) (__builtin_ffsll(x) - 1)
#define FIELD_PREP(m, v) (((__typeof__(m))(v) << __bf_shf(m)) & (m))
#define FIELD_PREP_CONST(m, v) FIELD_PREP(m, v)
#define FIELD_GET(m, v) ((__typeof__(m))(((v) & (m)) >> __bf_shf(m)))
#define FIELD_FIT(m, v) (!((((__typeof__(m))(v)) << __bf_shf(m)) & ~(m)))
#define FIELD_MAX(m) ((__typeof__(m))((m) >> __bf_shf(m)))
#define u8_encode_bits(v, m) ((u8)FIELD_PREP(m, v))
#define u16_encode_bits(v, m) ((u16)FIELD_PREP(m, v))
#define u32_encode_bits(v, m) ((u32)FIELD_PREP(m, v))
#define u64_encode_bits(v, m) ((u64)FIELD_PREP((u64)(m), (u64)(v)))
#define le16_encode_bits(v, m) ((__le16)FIELD_PREP(m, v))
#define le32_encode_bits(v, m) ((__le32)FIELD_PREP(m, v))
#define le64_encode_bits(v, m) ((__le64)FIELD_PREP((u64)(m), (u64)(v)))
#define u8_get_bits(v, m) ((u8)FIELD_GET(m, v))
#define u16_get_bits(v, m) ((u16)FIELD_GET(m, v))
#define u32_get_bits(v, m) ((u32)FIELD_GET(m, v))
#define u64_get_bits(v, m) ((u64)FIELD_GET((u64)(m), v))
#define le16_get_bits(v, m) ((u16)FIELD_GET(m, v))
#define le32_get_bits(v, m) ((u32)FIELD_GET(m, v))
#define le64_get_bits(v, m) ((u64)FIELD_GET((u64)(m), v))
#define u8_replace_bits(o, v, m) ((u8)(((o) & ~(m)) | FIELD_PREP(m, v)))
#define u16_replace_bits(o, v, m) ((u16)(((o) & ~(m)) | FIELD_PREP(m, v)))
#define u32_replace_bits(o, v, m) ((u32)(((o) & ~(m)) | FIELD_PREP(m, v)))
#define le16_replace_bits(o, v, m) u16_replace_bits(o, v, m)
#define le32_replace_bits(o, v, m) u32_replace_bits(o, v, m)
#define u8p_replace_bits(p, v, m) (*(p) = u8_replace_bits(*(p), v, m))
#define u16p_replace_bits(p, v, m) (*(p) = u16_replace_bits(*(p), v, m))
#define u32p_replace_bits(p, v, m) (*(p) = u32_replace_bits(*(p), v, m))
#define le16p_replace_bits(p, v, m) u16p_replace_bits(p, v, m)
#define le32p_replace_bits(p, v, m) u32p_replace_bits(p, v, m)
static inline int fls(unsigned x) { return x ? 32 - __builtin_clz(x) : 0; }
static inline int fls64(u64 x) { return x ? 64 - __builtin_clzll(x) : 0; }
#undef ffs
#define ffs(x) __builtin_ffs(x)
static inline unsigned long __ffs(unsigned long x) { return (unsigned long)__builtin_ctzl(x); }
static inline unsigned long __ffs64(u64 x) { return (unsigned long)__builtin_ctzll(x); }
static inline unsigned long ffz(unsigned long x) { return __ffs(~x); }
#define __fls(x) ((unsigned long)(BITS_PER_LONG - 1 - __builtin_clzl((unsigned long)(x))))
static inline int ilog2_k(unsigned long long x) { return 63 - __builtin_clzll(x); }
#define ilog2(x) ilog2_k((unsigned long long)(x))
#define order_base_2(n) ((n) > 1 ? ilog2((n) - 1) + 1 : 0)
static inline unsigned long roundup_pow_of_two(unsigned long x) { return x < 2 ? 1 : 1UL << fls((unsigned)(x - 1)); }
static inline unsigned long rounddown_pow_of_two(unsigned long x) { return 1UL << (fls((unsigned)x) - 1); }
#define is_power_of_2(n) ((n) != 0 && (((n) & ((n) - 1)) == 0))
static inline unsigned hweight8(unsigned x) { return __builtin_popcount(x & 0xff); }
static inline unsigned hweight16(unsigned x) { return __builtin_popcount(x & 0xffff); }
static inline unsigned hweight32(unsigned x) { return __builtin_popcount(x); }
static inline unsigned hweight64(u64 x) { return __builtin_popcountll(x); }
static inline unsigned long hweight_long(unsigned long x) { return __builtin_popcountl(x); }
static inline void set_bit(long n, volatile unsigned long* a) { a[n / BITS_PER_LONG] |= 1UL << (n % BITS_PER_LONG); }
static inline void clear_bit(long n, volatile unsigned long* a) { a[n / BITS_PER_LONG] &= ~(1UL << (n % BITS_PER_LONG)); }
static inline void change_bit(long n, volatile unsigned long* a) { a[n / BITS_PER_LONG] ^= 1UL << (n % BITS_PER_LONG); }
static inline int test_bit(long n, const volatile unsigned long* a) { return (int)((a[n / BITS_PER_LONG] >> (n % BITS_PER_LONG)) & 1); }
static inline int test_and_clear_bit(long n, volatile unsigned long* a) { int o = test_bit(n, a); clear_bit(n, a); return o; }
static inline int test_and_set_bit(long n, volatile unsigned long* a) { int o = test_bit(n, a); set_bit(n, a); return o; }
#define __set_bit(n, a) set_bit(n, a)
#define __clear_bit(n, a) clear_bit(n, a)
#define __test_and_set_bit(n, a) test_and_set_bit(n, a)
#define __test_and_clear_bit(n, a) test_and_clear_bit(n, a)
#define assign_bit(n, a, v) ((v) ? set_bit(n, a) : clear_bit(n, a))
#define __assign_bit(n, a, v) assign_bit(n, a, v)
#define bitmap_zero(a, n) memset(a, 0, BITS_TO_LONGS(n) * sizeof(long))
#define bitmap_fill(a, n) memset(a, 0xff, BITS_TO_LONGS(n) * sizeof(long))
static inline bool bitmap_empty(const unsigned long* a, unsigned n)
{
    unsigned i;
    for (i = 0; i < n; ++i)
        if (test_bit(i, a))
            return 0;
    return 1;
}
static inline unsigned bitmap_weight(const unsigned long* a, unsigned n)
{
    unsigned i, w = 0;
    for (i = 0; i < n; ++i)
        w += test_bit(i, a);
    return w;
}
static inline void bitmap_or(unsigned long* d, const unsigned long* a, const unsigned long* b, unsigned n)
{
    unsigned i;
    for (i = 0; i < BITS_TO_LONGS(n); ++i)
        d[i] = a[i] | b[i];
}
static inline void bitmap_copy(unsigned long* d, const unsigned long* s, unsigned n)
{
    memcpy(d, s, BITS_TO_LONGS(n) * sizeof(long));
}
static inline unsigned long mt76k_find_bit(const unsigned long* a, unsigned long n, unsigned long from, int set)
{
    while (from < n && test_bit((long)from, a) != set)
        ++from;
    return from < n ? from : n;
}
#define find_first_bit(a, n) mt76k_find_bit(a, n, 0, 1)
#define find_first_zero_bit(a, n) mt76k_find_bit(a, n, 0, 0)
#define find_next_bit(a, n, from) mt76k_find_bit(a, n, from, 1)
#define find_next_zero_bit(a, n, from) mt76k_find_bit(a, n, from, 0)
static inline unsigned long find_last_bit(const unsigned long* a, unsigned long n)
{
    unsigned long i = n;
    while (i--)
        if (test_bit((long)i, a))
            return i;
    return n;
}
#define for_each_set_bit(bit, addr, size)                                                                             \
    for ((bit) = find_first_bit(addr, size); (bit) < (size); (bit) = find_next_bit(addr, size, (bit) + 1))
#define for_each_clear_bit(bit, addr, size)                                                                           \
    for ((bit) = find_first_zero_bit(addr, size); (bit) < (size); (bit) = find_next_zero_bit(addr, size, (bit) + 1))

/* ---- byte order (x86: little endian) ---- */
#ifndef __LITTLE_ENDIAN
#define __LITTLE_ENDIAN 1234
#endif
#ifndef __LITTLE_ENDIAN_BITFIELD
#define __LITTLE_ENDIAN_BITFIELD
#endif
#undef __BIG_ENDIAN
#define swab16(x) ((u16)((u16)(x) << 8 | (u16)(x) >> 8))
#define swab32(x) ((u32)__builtin_bswap32((u32)(x)))
#define swab64(x) ((u64)__builtin_bswap64((u64)(x)))
#define cpu_to_le16(x) ((__le16)(x))
#define cpu_to_le32(x) ((__le32)(x))
#define cpu_to_le64(x) ((__le64)(x))
#define le16_to_cpu(x) ((u16)(x))
#define le32_to_cpu(x) ((u32)(x))
#define le64_to_cpu(x) ((u64)(x))
#define __cpu_to_le16(x) cpu_to_le16(x)
#define __cpu_to_le32(x) cpu_to_le32(x)
#define __le16_to_cpu(x) le16_to_cpu(x)
#define __le32_to_cpu(x) le32_to_cpu(x)
#define cpu_to_be16(x) swab16(x)
#define cpu_to_be32(x) swab32(x)
#define cpu_to_be64(x) swab64(x)
#define be16_to_cpu(x) swab16(x)
#define be32_to_cpu(x) swab32(x)
#define be64_to_cpu(x) swab64(x)
#define htons(x) swab16(x)
#define ntohs(x) swab16(x)
#define htonl(x) swab32(x)
#define ntohl(x) swab32(x)
#define le16_to_cpus(p) ((void)0)
#define le32_to_cpus(p) ((void)0)
#define cpu_to_le32s(p) ((void)0)
#define le16_add_cpu(p, v) (*(p) += (v))
#define le32_add_cpu(p, v) (*(p) += (v))
#define le16_to_cpup(p) (*(const u16*)(p))
#define le32_to_cpup(p) (*(const u32*)(p))
static inline u16 get_unaligned_le16(const void* p) { const u8* b = (const u8*)p; return (u16)(b[0] | b[1] << 8); }
static inline u32 get_unaligned_le24(const void* p) { const u8* b = (const u8*)p; return (u32)b[0] | (u32)b[1] << 8 | (u32)b[2] << 16; }
static inline u32 get_unaligned_le32(const void* p)
{
    const u8* b = (const u8*)p;
    return (u32)b[0] | (u32)b[1] << 8 | (u32)b[2] << 16 | (u32)b[3] << 24;
}
static inline u64 get_unaligned_le64(const void* p) { return get_unaligned_le32(p) | (u64)get_unaligned_le32((const u8*)p + 4) << 32; }
static inline u16 get_unaligned_be16(const void* p) { const u8* b = (const u8*)p; return (u16)(b[0] << 8 | b[1]); }
static inline u32 get_unaligned_be32(const void* p)
{
    const u8* b = (const u8*)p;
    return (u32)b[0] << 24 | (u32)b[1] << 16 | (u32)b[2] << 8 | (u32)b[3];
}
static inline void put_unaligned_le16(u16 v, void* p) { u8* b = (u8*)p; b[0] = (u8)v; b[1] = (u8)(v >> 8); }
static inline void put_unaligned_le24(u32 v, void* p) { u8* b = (u8*)p; b[0] = (u8)v; b[1] = (u8)(v >> 8); b[2] = (u8)(v >> 16); }
static inline void put_unaligned_le32(u32 v, void* p)
{
    u8* b = (u8*)p;
    b[0] = (u8)v;
    b[1] = (u8)(v >> 8);
    b[2] = (u8)(v >> 16);
    b[3] = (u8)(v >> 24);
}
static inline void put_unaligned_le64(u64 v, void* p) { put_unaligned_le32((u32)v, p); put_unaligned_le32((u32)(v >> 32), (u8*)p + 4); }
static inline void put_unaligned_be16(u16 v, void* p) { u8* b = (u8*)p; b[0] = (u8)(v >> 8); b[1] = (u8)v; }
static inline void put_unaligned_be32(u32 v, void* p) { put_unaligned_le32(swab32(v), p); }
#define get_unaligned(p) ({ __typeof__(*(p)) _v; memcpy(&_v, (p), sizeof(_v)); _v; })
#define put_unaligned(v, p) do { __typeof__(*(p)) _v = (v); memcpy((p), &_v, sizeof(_v)); } while (0)

/* ---- time: jiffies are milliseconds ---- */
extern volatile unsigned long jiffies;
void mt76k_tick(void);              /* jiffies = now */
long long mt76k_ns(void);
void mt76k_udelay(unsigned long us);
void mt76k_msleep(unsigned long ms);
#define HZ 1000
#define MSEC_PER_SEC 1000L
#define USEC_PER_MSEC 1000L
#define USEC_PER_SEC 1000000L
#define NSEC_PER_USEC 1000L
#define NSEC_PER_MSEC 1000000L
#define NSEC_PER_SEC 1000000000L
#define MAX_JIFFY_OFFSET ((LONG_MAX >> 1) - 1)
#define udelay(us) mt76k_udelay(us)
#define ndelay(ns) mt76k_udelay(1)
#define mdelay(ms) mt76k_msleep(ms)
#define msleep(ms) mt76k_msleep(ms)
#define msleep_interruptible(ms) (mt76k_msleep(ms), 0)
#define usleep_range(a, b) mt76k_udelay(a)
#define usleep_range_state(a, b, s) mt76k_udelay(a)
#define fsleep(us) mt76k_udelay(us)
#define ssleep(s) mt76k_msleep((s) * 1000)
#define msecs_to_jiffies(m) ((unsigned long)(m))
#define usecs_to_jiffies(u) ((unsigned long)((u) + 999) / 1000)
#define jiffies_to_msecs(j) ((unsigned)(j))
#define jiffies_to_usecs(j) ((unsigned)(j) * 1000u)
#define nsecs_to_jiffies(n) ((unsigned long)((n) / 1000000))
#define get_jiffies_64() ((u64)jiffies)
#define time_after(a, b) ((long)((b) - (a)) < 0)
#define time_before(a, b) time_after(b, a)
#define time_after_eq(a, b) ((long)((a) - (b)) >= 0)
#define time_before_eq(a, b) time_after_eq(b, a)
#define time_after32(a, b) ((s32)((u32)(b) - (u32)(a)) < 0)
#define time_before32(b, a) time_after32(a, b)
#define time_in_range(a, b, c) (time_after_eq(a, b) && time_before_eq(a, c))
#define time_is_after_jiffies(a) time_before(jiffies, a)
#define time_is_before_jiffies(a) time_after(jiffies, a)
#define time_is_after_eq_jiffies(a) time_before_eq(jiffies, a)
#define time_is_before_eq_jiffies(a) time_after_eq(jiffies, a)
#define round_jiffies(j) (j)
#define round_jiffies_relative(j) (j)
#define round_jiffies_up(j) (j)
#define ktime_get() ((ktime_t)mt76k_ns())
#define ktime_get_boottime() ktime_get()
#define ktime_get_real() ktime_get()
#define ktime_get_ns() ((u64)mt76k_ns())
#define ktime_get_boottime_ns() ktime_get_ns()
#define ktime_get_boottime_seconds() ((s64)(mt76k_ns() / NSEC_PER_SEC))
#define ktime_get_seconds() ktime_get_boottime_seconds()
#define ktime_get_real_seconds() ((s64)time(0))
#define ktime_to_ns(t) ((s64)(t))
#define ktime_to_us(t) ((s64)(t) / 1000)
#define ktime_to_ms(t) ((s64)(t) / 1000000)
#define ns_to_ktime(n) ((ktime_t)(n))
#define us_to_ktime(u) ((ktime_t)(u) * 1000)
#define ms_to_ktime(m) ((ktime_t)(m) * 1000000)
#define ktime_set(s, ns) ((ktime_t)(s) * NSEC_PER_SEC + (ns))
#define ktime_add(a, b) ((a) + (b))
#define ktime_add_ns(a, n) ((a) + (n))
#define ktime_add_us(a, u) ((a) + (ktime_t)(u) * 1000)
#define ktime_add_ms(a, m) ((a) + (ktime_t)(m) * 1000000)
#define ktime_sub(a, b) ((a) - (b))
#define ktime_compare(a, b) ((a) < (b) ? -1 : (a) > (b) ? 1 : 0)
#define ktime_after(a, b) ((a) > (b))
#define ktime_before(a, b) ((a) < (b))
#define ktime_us_delta(a, b) (((a) - (b)) / 1000)
#define ktime_ms_delta(a, b) (((a) - (b)) / 1000000)
#include <time.h>
/* linux/iopoll.h */
#define read_poll_timeout(op, val, cond, sleep_us, timeout_us, sleep_before, ...)                                     \
    ({                                                                                                              \
        long long _end = mt76k_ns() / 1000 + (long long)(timeout_us);                                               \
        int _r = 0;                                                                                                 \
        if (sleep_before && (sleep_us))                                                                             \
            mt76k_udelay(sleep_us);                                                                                 \
        for (;;) {                                                                                                  \
            (val) = op(__VA_ARGS__);                                                                                \
            if (cond)                                                                                               \
                break;                                                                                              \
            if ((timeout_us) && mt76k_ns() / 1000 > _end) {                                                         \
                (val) = op(__VA_ARGS__);                                                                            \
                _r = (cond) ? 0 : -ETIMEDOUT;                                                                       \
                break;                                                                                              \
            }                                                                                                       \
            if (sleep_us)                                                                                           \
                mt76k_udelay(sleep_us);                                                                             \
        }                                                                                                           \
        _r;                                                                                                         \
    })
#define read_poll_timeout_atomic(op, val, cond, delay_us, timeout_us, delay_before, ...)                            \
    read_poll_timeout(op, val, cond, delay_us, timeout_us, delay_before, __VA_ARGS__)
#define readx_poll_timeout(op, addr, val, cond, sleep_us, timeout_us)                                               \
    read_poll_timeout(op, val, cond, sleep_us, timeout_us, false, addr)
#define poll_timeout_us(op, cond, sleep_us, timeout_us, sleep_before)                                               \
    ({                                                                                                              \
        long long _end = mt76k_ns() / 1000 + (long long)(timeout_us);                                               \
        int _r = 0;                                                                                                 \
        if (sleep_before && (sleep_us))                                                                             \
            mt76k_udelay(sleep_us);                                                                                 \
        for (;;) {                                                                                                  \
            op;                                                                                                     \
            if (cond)                                                                                               \
                break;                                                                                              \
            if ((timeout_us) && mt76k_ns() / 1000 > _end) {                                                         \
                op;                                                                                                 \
                _r = (cond) ? 0 : -ETIMEDOUT;                                                                       \
                break;                                                                                              \
            }                                                                                                       \
            if (sleep_us)                                                                                           \
                mt76k_udelay(sleep_us);                                                                             \
        }                                                                                                           \
        _r;                                                                                                         \
    })

/* ---- logs ---- */
void mt76k_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
#define KERN_ERR ""
#define KERN_WARNING ""
#define KERN_INFO ""
#define KERN_DEBUG ""
#define KERN_CONT ""
#define printk(...) mt76k_log(__VA_ARGS__)
#define dev_err(d, ...) mt76k_log(__VA_ARGS__)
#define dev_warn(d, ...) mt76k_log(__VA_ARGS__)
#define dev_info(d, ...) mt76k_log(__VA_ARGS__)
#define dev_notice(d, ...) mt76k_log(__VA_ARGS__)
#define dev_dbg(d, ...) ((void)0)
#define dev_err_ratelimited(d, ...) mt76k_log(__VA_ARGS__)
#define dev_warn_ratelimited(d, ...) mt76k_log(__VA_ARGS__)
#define dev_info_ratelimited(d, ...) mt76k_log(__VA_ARGS__)
#define dev_dbg_ratelimited(d, ...) ((void)0)
#define dev_err_once(d, ...) mt76k_log(__VA_ARGS__)
#define dev_warn_once(d, ...) mt76k_log(__VA_ARGS__)
#define dev_info_once(d, ...) mt76k_log(__VA_ARGS__)
#define dev_err_probe(d, err, ...) (mt76k_log(__VA_ARGS__), (err))
#define pr_err(...) mt76k_log(__VA_ARGS__)
#define pr_warn(...) mt76k_log(__VA_ARGS__)
#define pr_info(...) mt76k_log(__VA_ARGS__)
#define pr_notice(...) mt76k_log(__VA_ARGS__)
#define pr_debug(...) ((void)0)
#define pr_err_once(...) mt76k_log(__VA_ARGS__)
#define pr_warn_once(...) mt76k_log(__VA_ARGS__)
#define pr_err_ratelimited(...) mt76k_log(__VA_ARGS__)
#define pr_warn_ratelimited(...) mt76k_log(__VA_ARGS__)
#define pr_info_ratelimited(...) mt76k_log(__VA_ARGS__)
#define wiphy_err(w, ...) mt76k_log(__VA_ARGS__)
#define wiphy_warn(w, ...) mt76k_log(__VA_ARGS__)
#define wiphy_info(w, ...) mt76k_log(__VA_ARGS__)
#define wiphy_dbg(w, ...) ((void)0)
#define net_ratelimit() 1
#define printk_ratelimit() 1
#define WARN_ON(c) ({ int _w = !!(c); if (_w) mt76k_log("WARN_ON %s:%d", __FILE__, __LINE__); _w; })
#define WARN_ON_ONCE(c) WARN_ON(c)
#define WARN(c, ...) ({ int _w = !!(c); if (_w) mt76k_log(__VA_ARGS__); _w; })
#define WARN_ONCE(c, ...) WARN(c, __VA_ARGS__)
#define BUG_ON(c) ((void)(c))
#define BUG() abort()
#define DUMP_PREFIX_NONE 0
#define DUMP_PREFIX_OFFSET 2
#define print_hex_dump(level, prefix, type, rowsize, groupsize, buf, len, ascii) ((void)(buf), (void)(len))
#define print_hex_dump_bytes(prefix, type, buf, len) ((void)(buf), (void)(len))

/* ---- errors in pointers ---- */
#define MAX_ERRNO 4095
#define IS_ERR_VALUE(x) ((unsigned long)(void*)(x) >= (unsigned long)-MAX_ERRNO)
static inline void* ERR_PTR(long e) { return (void*)e; }
static inline long PTR_ERR(const void* p) { return (long)p; }
static inline bool IS_ERR(const void* p) { return IS_ERR_VALUE((unsigned long)p); }
static inline bool IS_ERR_OR_NULL(const void* p) { return !p || IS_ERR(p); }
#define ERR_CAST(p) ((void*)(p))
#define PTR_ERR_OR_ZERO(p) (IS_ERR(p) ? PTR_ERR(p) : 0)
#define ENOTSUPP 524
#define EPROBE_DEFER 517
#ifndef EBADMSG
#define EBADMSG 77
#endif
#ifndef ENODATA
#define ENODATA 61
#endif
#ifndef ENOLINK
#define ENOLINK 67
#endif
#ifndef ERFKILL
#define ERFKILL 132
#endif
#ifndef ESHUTDOWN
#define ESHUTDOWN 108
#endif
#ifndef ECONNRESET
#define ECONNRESET 104
#endif
#ifndef EPROTO
#define EPROTO 71
#endif
#ifndef EOVERFLOW
#define EOVERFLOW 79
#endif
#ifndef EREMOTEIO
#define EREMOTEIO 121
#endif

/* ---- memory ---- */
#define GFP_KERNEL 0
#define GFP_ATOMIC 0
#define GFP_NOWAIT 0
#define GFP_DMA 0
#define GFP_DMA32 0
#define __GFP_ZERO 0x100
#define __GFP_NOWARN 0
#define __GFP_RETRY_MAYFAIL 0
#define kmalloc(n, f) malloc(n)
#define kzalloc(n, f) calloc(1, n)
#define kcalloc(n, s, f) calloc(n, s)
#define kmalloc_array(n, s, f) malloc((size_t)(n) * (s))
#define krealloc(p, n, f) realloc(p, n)
#define kmemdup(p, n, f) ({ size_t _n = (n); void* _d = malloc(_n ? _n : 1); if (_d) memcpy(_d, (p), _n); _d; })
#define kstrdup(s, f) strdup(s)
#define kfree(p) free((void*)(p))
#define kfree_sensitive(p) free((void*)(p))
#define kvfree(p) free((void*)(p))
#define kvzalloc(n, f) calloc(1, n)
#define kvmalloc(n, f) malloc(n)
#define kvcalloc(n, s, f) calloc(n, s)
#define kvmalloc_array(n, s, f) malloc((size_t)(n) * (s))
#define vmalloc(n) malloc(n)
#define vzalloc(n) calloc(1, n)
#define vfree(p) free((void*)(p))
#define kzalloc_obj(o, ...) calloc(1, sizeof(o))
#define kmalloc_obj(o, ...) malloc(sizeof(o))
#define kzalloc_objs(o, n, ...) calloc(n, sizeof(o))
#define kmalloc_objs(o, n, ...) malloc((size_t)(n) * sizeof(o))
#define kzalloc_flex(o, m, n, ...) calloc(1, sizeof(o) + sizeof((o).m[0]) * (size_t)(n))
/* devm_*: freed with the device in Linux; here at mt76_drv.stop (mt76k_devm list in the glue) */
void* mt76k_devm(void* p);
#define devm_kzalloc(d, n, f) mt76k_devm(calloc(1, n))
#define devm_kmalloc(d, n, f) mt76k_devm(malloc(n))
#define devm_kcalloc(d, n, s, f) mt76k_devm(calloc(n, s))
#define devm_kmalloc_array(d, n, s, f) mt76k_devm(malloc((size_t)(n) * (s)))
#define devm_kmemdup(d, p, n, f) mt76k_devm(kmemdup(p, n, f))
#define devm_kmemdup_array(d, p, n, s, f) mt76k_devm(kmemdup(p, (size_t)(n) * (s), f))
#define devm_kstrdup(d, s, f) mt76k_devm(strdup(s))
#define devm_kasprintf(d, f, ...) mt76k_devm(mt76k_asprintf(__VA_ARGS__))
#define devm_kfree(d, p) ((void)0)
#define devm_kzalloc_obj(d, o, ...) mt76k_devm(calloc(1, sizeof(o)))
#define devm_kzalloc_objs(d, o, n, ...) mt76k_devm(calloc(n, sizeof(o)))
#define devm_kmalloc_obj(d, o, ...) mt76k_devm(malloc(sizeof(o)))
char* mt76k_asprintf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
#define kasprintf(f, ...) mt76k_asprintf(__VA_ARGS__)
#define memzero_explicit(p, n) memset(p, 0, n)
#define unsafe_memcpy(d, s, n, why) memcpy(d, s, n)
static inline void* memchr_inv(const void* p, int c, size_t n)
{
    const u8* b = (const u8*)p;
    size_t i;
    for (i = 0; i < n; ++i)
        if (b[i] != (u8)c)
            return (void*)(b + i);
    return 0;
}
static inline bool mem_is_zero(const void* p, size_t n) { return !memchr_inv(p, 0, n); }
static inline ssize_t mt76k_strscpy(char* d, const char* s, size_t n)
{
    size_t l = strlen(s);
    if (!n)
        return -E2BIG;
    if (l >= n) {
        memcpy(d, s, n - 1);
        d[n - 1] = 0;
        return -E2BIG;
    }
    memcpy(d, s, l + 1);
    return (ssize_t)l;
}
/* strscpy(dst, src) takes dst's size; strscpy(dst, src, n) */
#define MT76K_PICK3(a, b, c, N, ...) N
#define strscpy(...) MT76K_PICK3(__VA_ARGS__, mt76k_strscpy, mt76k_strscpy2, 0)(__VA_ARGS__)
#define mt76k_strscpy2(d, s) mt76k_strscpy(d, s, sizeof(d))
#define strscpy_pad(...) MT76K_PICK3(__VA_ARGS__, mt76k_strscpy_pad, mt76k_strscpy_pad2, 0)(__VA_ARGS__)
#define mt76k_strscpy_pad(d, s, n) ({ memset(d, 0, n); mt76k_strscpy(d, s, n); })
#define mt76k_strscpy_pad2(d, s) mt76k_strscpy_pad(d, s, sizeof(d))
#define strtomem_pad(d, s, pad) do { size_t _l = strlen(s); memset(d, pad, sizeof(d)); memcpy(d, s, _l < sizeof(d) ? _l : sizeof(d)); } while (0)
#define strtomem(d, s) strtomem_pad(d, s, 0)
#define scnprintf(b, n, ...) ({ int _r = snprintf(b, n, __VA_ARGS__); (size_t)_r >= (size_t)(n) ? (int)(n) - 1 : _r; })
#define kstrtou8(s, b, r) ({ char* _e; unsigned long _v = strtoul(s, &_e, b); *(r) = (u8)_v; _e == (s) ? -EINVAL : 0; })
#define kstrtou16(s, b, r) ({ char* _e; unsigned long _v = strtoul(s, &_e, b); *(r) = (u16)_v; _e == (s) ? -EINVAL : 0; })
#define kstrtou32(s, b, r) ({ char* _e; unsigned long _v = strtoul(s, &_e, b); *(r) = (u32)_v; _e == (s) ? -EINVAL : 0; })
#define kstrtoint(s, b, r) ({ char* _e; long _v = strtol(s, &_e, b); *(r) = (int)_v; _e == (s) ? -EINVAL : 0; })
#define kstrtobool(s, r) ({ *(r) = (s)[0] == '1' || (s)[0] == 'y' || (s)[0] == 'Y'; 0; })
static inline int hex_to_bin(unsigned char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}
#define str_on_off(v) ((v) ? "on" : "off")
#define str_enabled_disabled(v) ((v) ? "enabled" : "disabled")
#define str_true_false(v) ((v) ? "true" : "false")
#define str_yes_no(v) ((v) ? "yes" : "no")

/* ---- atomics (under the big lock) ---- */
#define ATOMIC_INIT(i) { (i) }
#define atomic_read(a) READ_ONCE((a)->counter)
#define atomic_set(a, v) WRITE_ONCE((a)->counter, (v))
/* plain arithmetic: every caller holds the glue's one lock (the target's gcc, i386, has no inline __sync_* ops) */
#define atomic_inc(a) ((void)++(a)->counter)
#define atomic_dec(a) ((void)--(a)->counter)
#define atomic_add(v, a) ((void)((a)->counter += (v)))
#define atomic_sub(v, a) ((void)((a)->counter -= (v)))
#define atomic_inc_return(a) (++(a)->counter)
#define atomic_dec_return(a) (--(a)->counter)
#define atomic_add_return(v, a) ((a)->counter += (v))
#define atomic_sub_return(v, a) ((a)->counter -= (v))
#define atomic_dec_and_test(a) (--(a)->counter == 0)
#define atomic_inc_and_test(a) (++(a)->counter == 0)
#define atomic_fetch_inc(a) ((a)->counter++)
#define atomic_fetch_add(v, a) ({ int _o = (a)->counter; (a)->counter += (v); _o; })
#define atomic_cmpxchg(a, o, n) ({ int _o = (a)->counter; if (_o == (o)) (a)->counter = (n); _o; })
#define atomic_xchg(a, n) ({ int _o = (a)->counter; (a)->counter = (n); _o; })
#define atomic_add_unless(a, v, u) ({ int _c = (a)->counter; if (_c != (u)) (a)->counter += (v); _c != (u); })
#define atomic_inc_not_zero(a) atomic_add_unless(a, 1, 0)
#define atomic_dec_if_positive(a) ({ int _c = (a)->counter - 1; if (_c >= 0) (a)->counter = _c; _c; })
#define atomic64_read(a) ((a)->counter)
#define atomic64_set(a, v) ((a)->counter = (v))
#define atomic64_inc(a) (++(a)->counter)
#define atomic64_inc_return(a) (++(a)->counter)
#define atomic64_add_return(v, a) ((a)->counter += (v))
#define atomic64_add(v, a) ((a)->counter += (v))
#define cmpxchg(p, o, n) ({ __typeof__(*(p))* _p = (p); __typeof__(*(p)) _o = *_p; if (_o == (o)) *_p = (n); _o; })
#define xchg(p, n) ({ __typeof__(*(p)) _o = *(p); *(p) = (n); _o; })
#define try_cmpxchg(p, po, n) ({ __typeof__(*(p)) _o = cmpxchg(p, *(po), n); bool _s = _o == *(po); if (!_s) *(po) = _o; _s; })
#define refcount_set(r, v) atomic_set(&(r)->refs, v)
#define refcount_read(r) atomic_read(&(r)->refs)
#define refcount_inc(r) atomic_inc(&(r)->refs)
#define refcount_dec_and_test(r) atomic_dec_and_test(&(r)->refs)

/* ---- locks: one big lock (mt76_glue.c); mutexes real ---- */
struct mutex { int locked; unsigned long owner; };
void mt76k_mutex_lock(struct mutex* m);
int mt76k_mutex_trylock(struct mutex* m);
void mt76k_mutex_unlock(struct mutex* m);
#define DEFINE_MUTEX(n) struct mutex n = { 0, 0 }
#define mutex_init(m) memset((m), 0, sizeof(struct mutex))
#define mutex_lock(m) mt76k_mutex_lock(m)
#define mutex_lock_nested(m, s) mt76k_mutex_lock(m)
#define mutex_lock_interruptible(m) (mt76k_mutex_lock(m), 0)
#define mutex_trylock(m) mt76k_mutex_trylock(m)
#define mutex_unlock(m) mt76k_mutex_unlock(m)
#define mutex_is_locked(m) ((m)->locked)
#define mutex_destroy(m) ((void)0)
#define devm_mutex_init(d, m) (mutex_init(m), 0)
#define DEFINE_SPINLOCK(n) spinlock_t n = { 0 }
#define spin_lock_init(l) ((void)(l))
#define spin_lock(l) ((void)(l))
#define spin_unlock(l) ((void)(l))
#define spin_trylock(l) ((void)(l), 1)
#define spin_lock_bh(l) ((void)(l))
#define spin_unlock_bh(l) ((void)(l))
#define spin_trylock_bh(l) ((void)(l), 1)
#define spin_lock_irq(l) ((void)(l))
#define spin_unlock_irq(l) ((void)(l))
#define spin_lock_irqsave(l, f) ((void)(l), (f) = 0)
#define spin_unlock_irqrestore(l, f) ((void)(l), (void)(f))
#define spin_is_locked(l) 1
#define assert_spin_locked(l) ((void)0)
#define rwlock_init(l) ((void)(l))
#define read_lock(l) ((void)(l))
#define read_unlock(l) ((void)(l))
#define write_lock(l) ((void)(l))
#define write_unlock(l) ((void)(l))
#define read_lock_bh(l) ((void)(l))
#define read_unlock_bh(l) ((void)(l))
#define write_lock_bh(l) ((void)(l))
#define write_unlock_bh(l) ((void)(l))
/* linux/cleanup.h: guard(mutex)(&m) and scoped_guard: the lock taken, let go at the scope's end (cleanup attribute) */
static inline void mt76k_guard_mutex_end(struct mutex** m) { if (*m) mt76k_mutex_unlock(*m); }
static inline void mt76k_guard_nop_end(void* p) { (void)p; }
#define MT76K_CAT2(a, b) a##b
#define MT76K_CAT(a, b) MT76K_CAT2(a, b)
#define guard(kind) MT76K_GUARD_##kind
#define MT76K_GUARD_mutex(m) struct mutex* MT76K_CAT(_guard_, __LINE__) __attribute__((cleanup(mt76k_guard_mutex_end))) = (mt76k_mutex_lock(m), (m))
#define MT76K_GUARD_spinlock(l) int MT76K_CAT(_guard_, __LINE__) __attribute__((unused)) = ((void)(l), 0)
#define MT76K_GUARD_spinlock_bh(l) MT76K_GUARD_spinlock(l)
#define MT76K_GUARD_spinlock_irqsave(l) MT76K_GUARD_spinlock(l)
#define MT76K_GUARD_rcu() int MT76K_CAT(_guard_, __LINE__) __attribute__((unused)) = 0
#define MT76K_GUARD_wiphy(w) int MT76K_CAT(_guard_, __LINE__) __attribute__((unused)) = ((void)(w), 0)
#define scoped_guard(kind, ...) for (int _sg_once = 1; _sg_once; _sg_once = 0) for (guard(kind)(__VA_ARGS__); _sg_once; _sg_once = 0)
/* RCU: readers under the big lock; frees after a grace period: at the end of the entry (mt76k_call_rcu) */
struct rcu_head { struct rcu_head* next; void (*func)(struct rcu_head* h); };
#define callback_head rcu_head
void mt76k_call_rcu(struct rcu_head* h, void (*f)(struct rcu_head* h));
void mt76k_kfree_later(void* p);
#define call_rcu(h, f) mt76k_call_rcu(h, f)
#define kfree_rcu(p, field) mt76k_kfree_later((void*)(p))
#define kfree_rcu_mightsleep(p) mt76k_kfree_later((void*)(p))
#define kvfree_rcu(p, ...) mt76k_kfree_later((void*)(p))
#define synchronize_rcu() ((void)0)
#define synchronize_net() ((void)0)
#define rcu_barrier() ((void)0)
#define rcu_read_lock() ((void)0)
#define rcu_read_unlock() ((void)0)
#define rcu_read_lock_bh() ((void)0)
#define rcu_read_unlock_bh() ((void)0)
#define rcu_read_lock_held() 1
#define rcu_dereference(p) (p)
#define rcu_dereference_bh(p) (p)
#define rcu_dereference_raw(p) (p)
#define rcu_dereference_check(p, c) (p)
#define rcu_dereference_protected(p, c) (p)
#define rcu_access_pointer(p) (p)
#define rcu_assign_pointer(p, v) ((p) = (v))
#define RCU_INIT_POINTER(p, v) ((p) = (v))
#define rcu_replace_pointer(p, v, c) ({ __typeof__(p) _o = (p); (p) = (v); _o; })
#define unrcu_pointer(p) (p)

/* ---- lists ---- */
struct list_head { struct list_head *next, *prev; };
struct hlist_node { struct hlist_node *next, **pprev; };
struct hlist_head { struct hlist_node* first; };
#define LIST_HEAD_INIT(n) { &(n), &(n) }
#define LIST_HEAD(n) struct list_head n = LIST_HEAD_INIT(n)
static inline void INIT_LIST_HEAD(struct list_head* h) { h->next = h->prev = h; }
static inline void __list_add(struct list_head* n, struct list_head* prev, struct list_head* next)
{
    next->prev = n;
    n->next = next;
    n->prev = prev;
    prev->next = n;
}
static inline void list_add(struct list_head* n, struct list_head* h) { __list_add(n, h, h->next); }
static inline void list_add_tail(struct list_head* n, struct list_head* h) { __list_add(n, h->prev, h); }
static inline void __list_del_entry(struct list_head* e)
{
    e->prev->next = e->next;
    e->next->prev = e->prev;
}
static inline void list_del(struct list_head* e)
{
    __list_del_entry(e);
    e->next = e->prev = e;
}
static inline void list_del_init(struct list_head* e)
{
    __list_del_entry(e);
    INIT_LIST_HEAD(e);
}
static inline void list_move(struct list_head* e, struct list_head* h) { __list_del_entry(e); list_add(e, h); }
static inline void list_move_tail(struct list_head* e, struct list_head* h) { __list_del_entry(e); list_add_tail(e, h); }
static inline int list_empty(const struct list_head* h) { return h->next == h; }
static inline int list_is_last(const struct list_head* e, const struct list_head* h) { return e->next == h; }
static inline int list_is_first(const struct list_head* e, const struct list_head* h) { return e->prev == h; }
static inline void list_splice_tail_init(struct list_head* l, struct list_head* h)
{
    if (!list_empty(l)) {
        l->next->prev = h->prev;
        h->prev->next = l->next;
        l->prev->next = h;
        h->prev = l->prev;
        INIT_LIST_HEAD(l);
    }
}
static inline void list_splice_init(struct list_head* l, struct list_head* h)
{
    if (!list_empty(l)) {
        struct list_head *f = l->next, *t = l->prev, *at = h->next;
        f->prev = h;
        h->next = f;
        t->next = at;
        at->prev = t;
        INIT_LIST_HEAD(l);
    }
}
static inline void list_splice_tail(struct list_head* l, struct list_head* h)
{
    if (!list_empty(l)) {
        l->next->prev = h->prev;
        h->prev->next = l->next;
        l->prev->next = h;
        h->prev = l->prev;
    }
}
#define list_splice(l, h) do { struct list_head _t; INIT_LIST_HEAD(&_t); list_splice_init(l, h); } while (0)
static inline size_t list_count_nodes(const struct list_head* h)
{
    size_t n = 0;
    const struct list_head* p;
    for (p = h->next; p != h; p = p->next)
        ++n;
    return n;
}
#define list_entry(p, t, m) container_of(p, t, m)
#define list_first_entry(h, t, m) list_entry((h)->next, t, m)
#define list_last_entry(h, t, m) list_entry((h)->prev, t, m)
#define list_first_entry_or_null(h, t, m) (list_empty(h) ? 0 : list_first_entry(h, t, m))
#define list_next_entry(pos, m) list_entry((pos)->m.next, __typeof__(*(pos)), m)
#define list_prev_entry(pos, m) list_entry((pos)->m.prev, __typeof__(*(pos)), m)
#define list_entry_is_head(pos, head, m) (&(pos)->m == (head))
#define list_for_each(p, h) for (p = (h)->next; p != (h); p = p->next)
#define list_for_each_safe(p, n, h) for (p = (h)->next, n = p->next; p != (h); p = n, n = p->next)
#define list_for_each_entry(pos, head, m)                                                                             \
    for (pos = list_entry((head)->next, __typeof__(*pos), m); &pos->m != (head);                                    \
         pos = list_entry(pos->m.next, __typeof__(*pos), m))
#define list_for_each_entry_reverse(pos, head, m)                                                                     \
    for (pos = list_entry((head)->prev, __typeof__(*pos), m); &pos->m != (head);                                    \
         pos = list_entry(pos->m.prev, __typeof__(*pos), m))
#define list_for_each_entry_safe(pos, n, head, m)                                                                     \
    for (pos = list_entry((head)->next, __typeof__(*pos), m), n = list_entry(pos->m.next, __typeof__(*pos), m);     \
         &pos->m != (head); pos = n, n = list_entry(n->m.next, __typeof__(*n), m))
#define list_for_each_entry_continue(pos, head, m)                                                                    \
    for (pos = list_entry(pos->m.next, __typeof__(*pos), m); &pos->m != (head);                                     \
         pos = list_entry(pos->m.next, __typeof__(*pos), m))
#define list_for_each_entry_rcu(pos, head, m, ...) list_for_each_entry(pos, head, m)
#define list_add_rcu(n, h) list_add(n, h)
#define list_add_tail_rcu(n, h) list_add_tail(n, h)
#define list_del_rcu(e) __list_del_entry(e)
#define list_first_or_null_rcu(h, t, m) list_first_entry_or_null(h, t, m)
#define list_empty_careful(h) list_empty(h)
#define INIT_HLIST_HEAD(h) ((h)->first = 0)
#define HLIST_HEAD_INIT { 0 }
#define hlist_empty(h) (!(h)->first)
static inline void hlist_add_head(struct hlist_node* n, struct hlist_head* h)
{
    n->next = h->first;
    if (h->first)
        h->first->pprev = &n->next;
    h->first = n;
    n->pprev = &h->first;
}
static inline void hlist_del(struct hlist_node* n)
{
    *n->pprev = n->next;
    if (n->next)
        n->next->pprev = n->pprev;
}
#define hlist_del_init(n) hlist_del(n)
#define hlist_add_head_rcu(n, h) hlist_add_head(n, h)
#define hlist_del_rcu(n) hlist_del(n)
#define hlist_entry(p, t, m) container_of(p, t, m)
#define hlist_entry_safe(p, t, m) ({ __typeof__(p) _p = (p); _p ? hlist_entry(_p, t, m) : 0; })
#define hlist_for_each_entry(pos, head, m)                                                                            \
    for (pos = hlist_entry_safe((head)->first, __typeof__(*(pos)), m); pos;                                         \
         pos = hlist_entry_safe((pos)->m.next, __typeof__(*(pos)), m))
#define hlist_for_each_entry_rcu(pos, head, m, ...) hlist_for_each_entry(pos, head, m)
#define hlist_for_each_entry_safe(pos, n, head, m)                                                                    \
    for (pos = hlist_entry_safe((head)->first, __typeof__(*pos), m); pos && ({ n = pos->m.next; 1; });              \
         pos = hlist_entry_safe(n, __typeof__(*pos), m))

/* ---- works, timers, tasklets, workers: run by the glue (mt76k_run) ---- */
struct work_struct;
typedef void (*work_func_t)(struct work_struct* w);
struct work_struct { work_func_t func; struct work_struct* next; long long due; bool pending, running; };
struct delayed_work { struct work_struct work; };
struct rcu_work { struct work_struct work; };
struct workqueue_struct { int x; };
extern struct workqueue_struct mt76k_wq;
#define system_wq (&mt76k_wq)
#define system_highpri_wq (&mt76k_wq)
#define system_unbound_wq (&mt76k_wq)
#define system_long_wq (&mt76k_wq)
#define system_freezable_wq (&mt76k_wq)
#define system_power_efficient_wq (&mt76k_wq)
#define alloc_workqueue(...) (&mt76k_wq)
#define alloc_ordered_workqueue(...) (&mt76k_wq)
#define create_singlethread_workqueue(n) (&mt76k_wq)
#define create_freezable_workqueue(n) (&mt76k_wq)
#define destroy_workqueue(q) ((void)0)
#define flush_workqueue(q) mt76k_run()
#define drain_workqueue(q) mt76k_run()
#define WQ_HIGHPRI 0
#define WQ_UNBOUND 0
#define WQ_MEM_RECLAIM 0
#define WQ_FREEZABLE 0
#define WQ_PERCPU 0
#define INIT_WORK(w, f) ((w)->func = (f), (w)->pending = 0, (w)->running = 0, (w)->next = 0)
#define INIT_DELAYED_WORK(d, f) INIT_WORK(&(d)->work, f)
#define INIT_RCU_WORK(d, f) INIT_WORK(&(d)->work, (work_func_t)(f))
#define __INIT_WORK(w, f, s) INIT_WORK(w, f)
void mt76k_queue_work(struct work_struct* w, unsigned long delay_ms, int again);   /* again: mod_delayed_work's */
bool mt76k_cancel_work(struct work_struct* w);
void mt76k_run(void);
#define queue_work(q, w) (mt76k_queue_work(w, 0, 0), true)
#define queue_delayed_work(q, d, delay) (mt76k_queue_work(&(d)->work, delay, 0), true)
#define mod_delayed_work(q, d, delay) (mt76k_queue_work(&(d)->work, delay, 1), true)
#define schedule_work(w) queue_work(0, w)
#define schedule_delayed_work(d, delay) queue_delayed_work(0, d, delay)
#define queue_rcu_work(q, d) queue_work(q, &(d)->work)
#define cancel_work_sync(w) mt76k_cancel_work(w)
#define cancel_work(w) mt76k_cancel_work(w)
#define cancel_delayed_work_sync(d) mt76k_cancel_work(&(d)->work)
#define cancel_delayed_work(d) mt76k_cancel_work(&(d)->work)
#define disable_work_sync(w) mt76k_cancel_work(w)
#define enable_work(w) true
#define enable_delayed_work(d) true
#define disable_work(w) mt76k_cancel_work(w)
#define disable_delayed_work(d) mt76k_cancel_work(&(d)->work)
#define disable_delayed_work_sync(d) mt76k_cancel_work(&(d)->work)
#define flush_work(w) (mt76k_run(), false)
#define flush_delayed_work(d) (mt76k_run(), false)
#define work_pending(w) ((w)->pending)
#define delayed_work_pending(d) ((d)->work.pending)
#define to_delayed_work(w) container_of(w, struct delayed_work, work)
#define current_work() ((struct work_struct*)0)
struct timer_list { struct work_struct w; void (*function)(struct timer_list* t); unsigned long expires; };
void mt76k_timer_fire(struct work_struct* w);
#define timer_setup(t, f, flags) (INIT_WORK(&(t)->w, mt76k_timer_fire), (t)->function = (f))
#define mod_timer(t, e) ((t)->expires = (e), mt76k_queue_work(&(t)->w, (unsigned long)((long)((e) - jiffies) > 0 ? (e) - jiffies : 0), 1), 0)
#define add_timer(t) mod_timer(t, (t)->expires)
#define del_timer(t) (mt76k_cancel_work(&(t)->w) ? 1 : 0)
#define del_timer_sync(t) del_timer(t)
#define timer_delete(t) del_timer(t)
#define timer_delete_sync(t) del_timer(t)
#define timer_shutdown_sync(t) del_timer(t)
#define timer_pending(t) ((t)->w.pending)
#define from_timer(var, t, field) container_of(t, __typeof__(*(var)), field)
#define timer_container_of(var, t, field) container_of(t, __typeof__(*(var)), field)
enum hrtimer_restart { HRTIMER_NORESTART, HRTIMER_RESTART };
enum hrtimer_mode { HRTIMER_MODE_ABS = 0, HRTIMER_MODE_REL = 1, HRTIMER_MODE_REL_SOFT = 1, HRTIMER_MODE_ABS_SOFT = 0 };
#define CLOCK_MONOTONIC_K 1
struct hrtimer { struct work_struct w; enum hrtimer_restart (*function)(struct hrtimer* t); ktime_t expires; };
void mt76k_hrtimer_fire(struct work_struct* w);
void mt76k_hrtimer_start(struct hrtimer* t, ktime_t time, int mode);
#define hrtimer_setup(t, f, clock, mode) (INIT_WORK(&(t)->w, mt76k_hrtimer_fire), (t)->function = (f))
#define hrtimer_init(t, clock, mode) INIT_WORK(&(t)->w, mt76k_hrtimer_fire)
#define hrtimer_start(t, time, mode) mt76k_hrtimer_start(t, time, mode)
#define hrtimer_cancel(t) (mt76k_cancel_work(&(t)->w) ? 1 : 0)
#define hrtimer_try_to_cancel(t) hrtimer_cancel(t)
#define hrtimer_active(t) ((t)->w.pending)
#define hrtimer_is_queued(t) ((t)->w.pending)
#define hrtimer_forward_now(t, iv) ((t)->expires = ktime_get() + (iv), 1)
#define hrtimer_forward(t, now, iv) ((t)->expires = (now) + (iv), 1)
#define hrtimer_get_expires(t) ((t)->expires)
#define hrtimer_set_expires(t, e) ((t)->expires = (e))
struct tasklet_struct { struct work_struct w; void (*func)(unsigned long data); void (*callback)(struct tasklet_struct* t);
                        unsigned long data; int disabled; };
void mt76k_tasklet_fire(struct work_struct* w);
#define tasklet_init(t, f, d) (INIT_WORK(&(t)->w, mt76k_tasklet_fire), (t)->func = (f), (t)->callback = 0, (t)->data = (d), (t)->disabled = 0)
#define tasklet_setup(t, f) (INIT_WORK(&(t)->w, mt76k_tasklet_fire), (t)->func = 0, (t)->callback = (f), (t)->disabled = 0)
#define tasklet_schedule(t) mt76k_queue_work(&(t)->w, 0, 0)
#define tasklet_hi_schedule(t) tasklet_schedule(t)
#define tasklet_disable(t) (++(t)->disabled)
#define tasklet_disable_nosync(t) (++(t)->disabled)
#define tasklet_enable(t) (--(t)->disabled)
#define tasklet_kill(t) mt76k_cancel_work(&(t)->w)
#define from_tasklet(var, t, field) container_of(t, __typeof__(*(var)), field)
/* kthreads: mt76's workers (util.c's __mt76_worker_fn): one round when woken, as a work (mt76_glue.c) */
struct task_struct { struct work_struct w; int (*fn)(void* data); void* data; bool stop, park, round_done; char comm[24]; };
struct task_struct* mt76k_kthread(int (*fn)(void* data), void* data);
void mt76k_kthread_stop(struct task_struct* t);
extern struct task_struct* mt76k_current;
#define current mt76k_current
#define kthread_run(fn, data, ...) mt76k_kthread(fn, data)
#define kthread_create(fn, data, ...) mt76k_kthread(fn, data)
#define kthread_stop(t) (mt76k_kthread_stop(t), 0)
#define kthread_park(t) ((t)->park = 1, 0)
#define kthread_unpark(t) ((t)->park = 0, mt76k_queue_work(&(t)->w, 0, 0))
#define kthread_should_stop() (!mt76k_current || mt76k_current->stop || mt76k_current->round_done)
#define kthread_should_park() (mt76k_current && mt76k_current->park)
#define kthread_parkme() (mt76k_current->round_done = 1)
#define wake_up_process(t) (mt76k_queue_work(&(t)->w, 0, 0), 1)
#define TASK_RUNNING 0
#define TASK_INTERRUPTIBLE 1
#define TASK_UNINTERRUPTIBLE 2
#define set_current_state(s) ((void)0)
#define __set_current_state(s) ((void)0)
#define schedule() (mt76k_current ? (void)(mt76k_current->round_done = 1) : (void)0)
#define schedule_timeout(t) (mt76k_msleep(t), 0)
#define schedule_timeout_interruptible(t) (mt76k_msleep(t), 0)
#define sched_set_fifo_low(t) ((void)0)
#define sched_set_fifo(t) ((void)0)
#define signal_pending(t) 0
/* waits: the condition, reading the stick while waiting (mt76k_pump) */
void mt76k_pump(int ms);
#define init_waitqueue_head(q) ((void)(q))
#define wake_up(q) ((void)(q))
#define wake_up_all(q) ((void)(q))
#define wake_up_interruptible(q) ((void)(q))
#define wait_event_timeout(q, cond, t)                                                                              \
    ({                                                                                                              \
        long long _end = (long long)jiffies + (long long)(t);                                                       \
        long _left;                                                                                                 \
        for (;;) {                                                                                                  \
            mt76k_tick();                                                                                           \
            _left = (long)(_end - (long long)jiffies);                                                              \
            if (cond) {                                                                                             \
                _left = _left < 1 ? 1 : _left;                                                                      \
                break;                                                                                              \
            }                                                                                                       \
            if (_left <= 0) {                                                                                       \
                _left = (cond) ? 1 : 0;                                                                             \
                break;                                                                                              \
            }                                                                                                       \
            mt76k_pump(_left < 20 ? (int)_left : 20);                                                               \
        }                                                                                                           \
        _left;                                                                                                      \
    })
#define wait_event_interruptible_timeout(q, cond, t) wait_event_timeout(q, cond, t)
#define wait_event_killable_timeout(q, cond, t) wait_event_timeout(q, cond, t)
#define wait_event(q, cond) ((void)wait_event_timeout(q, cond, 60000))
#define wait_event_interruptible(q, cond) (wait_event(q, cond), 0)
struct completion { int done; };
#define DECLARE_COMPLETION_ONSTACK(c) struct completion c = { 0 }
#define init_completion(c) ((c)->done = 0)
#define reinit_completion(c) ((c)->done = 0)
#define complete(c) ((c)->done = 1)
#define complete_all(c) ((c)->done = 1)
#define completion_done(c) ((c)->done)
#define wait_for_completion_timeout(c, t) ((unsigned long)wait_event_timeout(0, (c)->done, t))
#define wait_for_completion_interruptible_timeout(c, t) wait_for_completion_timeout(c, t)
#define wait_for_completion(c) ((void)wait_event_timeout(0, (c)->done, 60000))

/* ---- linux/idr.h: small numbers for pointers (the glue) ---- */
struct idr { void** p; int n; };
#define DEFINE_IDR(n) struct idr n = { 0, 0 }
#define idr_init(i) ((i)->p = 0, (i)->n = 0)
int mt76k_idr_alloc(struct idr* i, void* ptr, int start, int end);
void* mt76k_idr_remove(struct idr* i, int id);
void* mt76k_idr_find(const struct idr* i, int id);
void* mt76k_idr_get_next(const struct idr* i, int* id);
#define idr_alloc(i, ptr, s, e, f) mt76k_idr_alloc(i, ptr, s, e)
#define idr_remove(i, id) mt76k_idr_remove(i, id)
#define idr_find(i, id) mt76k_idr_find(i, id)
#define idr_get_next(i, id) mt76k_idr_get_next(i, id)
#define idr_replace(i, ptr, id) ({ void* _o = mt76k_idr_find(i, id); if ((id) >= 0 && (id) < (i)->n) (i)->p[id] = (ptr); _o; })
#define idr_destroy(i) (free((i)->p), (i)->p = 0, (i)->n = 0)
#define idr_is_empty(i) ({ int _k = 0; mt76k_idr_get_next(i, &_k) == 0; })
#define idr_for_each_entry(i, e, id) for ((id) = 0; ((e) = mt76k_idr_get_next(i, &(id))) != 0; ++(id))

/* ---- linux/firmware.h ---- */
struct firmware { size_t size; const u8* data; };
struct device;
int mt76k_request_firmware(const struct firmware** fw, const char* name);
#define request_firmware(fw, name, dev) mt76k_request_firmware(fw, name)
#define request_firmware_direct(fw, name, dev) mt76k_request_firmware(fw, name)
#define firmware_request_nowarn(fw, name, dev) mt76k_request_firmware(fw, name)
#define release_firmware(fw) ((void)(fw))

/* ---- linux/device.h, of, nvmem, mtd: one USB device, no device tree ---- */
struct device_driver { const char* name; };
struct device_node { const char* name; };
struct property { const char* name; int length; void* value; };
struct device { void* driver_data; struct device_node* of_node; struct device* parent; const char* init_name;
                struct device_driver* driver; };
#define dev_get_drvdata(d) ((d)->driver_data)
#define dev_set_drvdata(d, p) ((d)->driver_data = (p))
#define dev_name(d) "mt76"
#define get_device(d) (d)
#define put_device(d) ((void)0)
#define device_init_wakeup(d, v) 0
#define device_set_wakeup_enable(d, v) 0
#define device_may_wakeup(d) 0
#define dev_to_node(d) 0
#define dev_of_node(d) ((struct device_node*)0)
#define of_get_property(n, name, len) ((const void*)0)
#define of_find_property(n, name, len) ((struct property*)0)
#define of_property_read_u32(n, name, v) (-ENODEV)
#define of_property_read_u32_index(n, name, i, v) (-ENODEV)
#define of_property_read_string(n, name, v) (-ENODEV)
#define of_property_read_bool(n, name) false
#define of_property_present(n, name) false
#define of_property_match_string(n, name, s) (-ENODEV)
#define of_get_child_by_name(n, name) ((struct device_node*)0)
#define of_get_mac_address(n, a) (-ENODEV)
#define of_node_put(n) ((void)0)
#define of_node_get(n) (n)
#define of_parse_phandle(n, name, i) ((struct device_node*)0)
#define of_device_is_available(n) false
#define of_device_is_compatible(n, c) 0
#define of_find_node_by_phandle(p) ((struct device_node*)0)
#define of_get_parent(n) ((struct device_node*)0)
#define of_prop_next_string(p, cur) ((const char*)0)
#define of_property_for_each_string(n, name, p, s) for ((p) = 0, (s) = 0; s; )
#define dev_coredumpv(d, data, n, gfp) vfree(data)
#define dev_coredumpm(...) ((void)0)
#define for_each_child_of_node(p, c) for ((c) = 0; c; )
#define for_each_available_child_of_node(p, c) for ((c) = 0; c; )
#define dev_fwnode(d) ((void*)0)
#define fwnode_handle_put(f) ((void)0)

/* ---- DMA (USB: none) ---- */
enum dma_data_direction { DMA_BIDIRECTIONAL = 0, DMA_TO_DEVICE = 1, DMA_FROM_DEVICE = 2, DMA_NONE = 3 };
#define dma_map_single(d, p, n, dir) ((dma_addr_t)(unsigned long)(p))
#define dma_unmap_single(d, a, n, dir) ((void)0)
#define dma_mapping_error(d, a) 0
#define dma_sync_single_for_cpu(d, a, n, dir) ((void)0)
#define dma_sync_single_for_device(d, a, n, dir) ((void)0)
#define dma_alloc_coherent(d, n, a, f) calloc(1, n)
#define dmam_alloc_coherent(d, n, a, f) calloc(1, n)
#define dma_free_coherent(d, n, p, a) free(p)
#define DMA_BIT_MASK(n) (((n) == 64) ? ~0ULL : ((1ULL << (n)) - 1))
#define readl(a) 0u
#define writel(v, a) ((void)0)
#define ioread32(a) 0u
#define iowrite32(v, a) ((void)0)
#define memcpy_toio(d, s, n) memcpy((void*)(d), s, n)
#define memcpy_fromio(d, s, n) memcpy(d, (const void*)(s), n)
#define memset_io(d, c, n) memset((void*)(d), c, n)
#define __iowrite32_copy(d, s, n) memcpy(d, s, (n) * 4)
#define __ioread32_copy(d, s, n) memcpy(d, s, (n) * 4)

/* ---- debugfs, sysfs, hwmon, thermal, leds: none ---- */
struct dentry { int x; };
struct seq_file { void* private; };
struct file { void* private_data; };
struct inode { void* i_private; };
struct file_operations { struct module* owner; int (*open)(struct inode* i, struct file* f);
                         long (*read)(struct file* f, char* b, size_t n, long long* pos);
                         long (*write)(struct file* f, const char* b, size_t n, long long* pos);
                         long long (*llseek)(struct file* f, long long o, int w); int (*release)(struct inode* i, struct file* f); };
#define debugfs_create_dir(n, p) ((struct dentry*)0)
#define debugfs_create_file(n, m, p, d, f) ((struct dentry*)0)
#define debugfs_create_u8(n, m, p, v) ((void)0)
#define debugfs_create_u16(n, m, p, v) ((void)0)
#define debugfs_create_u32(n, m, p, v) ((void)0)
#define debugfs_create_bool(n, m, p, v) ((void)0)
#define debugfs_create_blob(n, m, p, b) ((struct dentry*)0)
#define debugfs_create_devm_seqfile(d, n, p, f) ((struct dentry*)0)
#define debugfs_remove_recursive(d) ((void)0)
#define DEFINE_DEBUGFS_ATTRIBUTE(n, g, s, f) static const struct file_operations n
#define DEFINE_SHOW_ATTRIBUTE(n) static const struct file_operations n##_fops
#define seq_printf(s, ...) ((void)0)
#define seq_puts(s, t) ((void)0)
#define seq_putc(s, c) ((void)0)
#define simple_open 0
#define default_llseek 0
#define simple_read_from_buffer(b, n, pos, f, l) 0
struct attribute { const char* name; unsigned short mode; };
struct attribute_group { const struct attribute** attrs; };
struct device_attribute { struct attribute attr; };
struct sensor_device_attribute { struct device_attribute dev_attr; int index; };
#define SENSOR_DEVICE_ATTR(n, m, s, st, i) struct sensor_device_attribute sensor_dev_attr_##n = { { { #n, 0 } }, i }
#define SENSOR_DEVICE_ATTR_RO(n, f, i) SENSOR_DEVICE_ATTR(n, 0444, 0, 0, i)
#define SENSOR_DEVICE_ATTR_RW(n, f, i) SENSOR_DEVICE_ATTR(n, 0644, 0, 0, i)
#define ATTRIBUTE_GROUPS(n) static const struct attribute_group* n##_groups[] = { 0 }
#define to_sensor_dev_attr(a) container_of(a, struct sensor_device_attribute, dev_attr)
#define devm_hwmon_device_register_with_groups(d, n, p, g) ((struct device*)0)
#define devm_hwmon_device_register_with_info(d, n, p, c, g) ((struct device*)0)
#define sysfs_emit(b, ...) sprintf(b, __VA_ARGS__)
struct thermal_cooling_device { void* devdata; };
struct thermal_cooling_device_ops { int x; };
#define devm_thermal_of_cooling_device_register(d, n, t, p, o) ((struct thermal_cooling_device*)0)
#define thermal_cooling_device_register(t, p, o) ((struct thermal_cooling_device*)0)
#define thermal_cooling_device_unregister(c) ((void)0)
enum led_brightness { LED_OFF = 0, LED_ON = 1, LED_HALF = 127, LED_FULL = 255 };
struct led_classdev { const char* name; enum led_brightness brightness; int max_brightness;
                      void (*brightness_set)(struct led_classdev* c, enum led_brightness b);
                      int (*blink_set)(struct led_classdev* c, unsigned long* on, unsigned long* off);
                      const char* default_trigger; };
#define led_classdev_register(d, c) 0
#define devm_led_classdev_register(d, c) 0
#define led_classdev_unregister(c) ((void)0)
struct nvmem_cell;
#define of_nvmem_cell_get(n, name) ((struct nvmem_cell*)ERR_PTR(-ENOENT))
#define nvmem_cell_read(c, l) ((void*)ERR_PTR(-ENOENT))
#define nvmem_cell_put(c) ((void)0)
struct mtd_info { int x; };
#define get_mtd_device_nm(n) ((struct mtd_info*)ERR_PTR(-ENODEV))
#define put_mtd_device(m) ((void)0)
#define mtd_read(m, o, l, r, b) (-ENODEV)
#define mtd_is_bitflip(e) 0
#define of_get_mtd_device_by_node(n) ((struct mtd_info*)ERR_PTR(-ENODEV))
struct platform_device { struct device dev; };
struct pci_dev { struct device dev; };
struct pci_driver { const char* name; };
struct sdio_func { struct device dev; };
struct regmap;
struct dmi_system_id { int x; };
struct debugfs_blob_wrapper { void* data; unsigned long size; };
/* linux/soc/mediatek/mtk_wed.h, soc/airoha/airoha_offload.h: no WED or NPU on a USB stick */
struct mtk_wed_device { struct { u32 token_start; u16 nbuf; u16 rx_nbuf; } wlan; int x; };
enum mtk_wed_wo_cmd { WED_WO_STA_REC = 0x6 };
#define mtk_wed_device_active(w) false
#define mtk_wed_device_update_msg(w, id, d, n) (-ENODEV)
#define mtk_wed_device_reg_read(w, r) 0u
#define mtk_wed_device_reg_write(w, r, v) ((void)0)
#define mtk_wed_device_irq_get(w, m) 0u
#define mtk_wed_device_dma_reset(w) ((void)0)
#define mtk_wed_get_rx_capa(w) false
struct airoha_npu;
struct airoha_ppe_dev;
enum airoha_npu_wlan_set_cmd { AIROHA_NPU_WLAN_SET_DUMMY };
enum airoha_npu_wlan_get_cmd { AIROHA_NPU_WLAN_GET_DUMMY };
#define airoha_npu_wlan_send_msg(npu, i, cmd, d, n, g) (-EOPNOTSUPP)
#define airoha_npu_wlan_get_msg(npu, i, cmd, d, n, g) (-EOPNOTSUPP)

/* ---- uuid, sort, kfifo-free, ctype ---- */
void mt76k_sort(void* base, size_t num, size_t size, int (*cmp)(const void* a, const void* b), void* swap_fn);
#define sort(b, n, s, c, sw) mt76k_sort(b, n, s, c, (void*)(sw))

#include "kcompat_mac80211.h"

#endif
