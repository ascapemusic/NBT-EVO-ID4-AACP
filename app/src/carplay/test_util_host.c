/* Host test: SRP with numbers that begin with zero bytes, the numbers made ahead, waits while the wall clock may jump, small
 * files that are never seen empty or half old, the log's limit.   test_util_host FOLDER
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include "mbedtls/bignum.h"
#include "cp.h"
#include "cp_clock.h"
#include "cp_crypto.h"

struct cp_options g_opt;
volatile int g_stop;
static int bad;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "WRONG line %d: %s\n", __LINE__, #c); bad = 1; } } while (0)

/* RFC 5054, 3072 bit */
static const char N_HEX[] =
    "FFFFFFFFFFFFFFFFC90FDAA22168C234C4C6628B80DC1CD129024E088A67CC74020BBEA63B139B22514A08798E3404DDEF9519B3CD3A431B"
    "302B0A6DF25F14374FE1356D6D51C245E485B576625E7EC6F44C42E9A637ED6B0BFF5CB6F406B7EDEE386BFB5A899FA5AE9F24117C4B1FE6"
    "49286651ECE45B3DC2007CB8A163BF0598DA48361C55D39A69163FA8FD24CF5F83655D23DCA3AD961C62F356208552BB9ED529077096966D"
    "670C354E4ABC9804F1746C08CA18217C32905E462E36CE3BE39E772C180E86039B2783A2EC07A28FB5C55DF06F4C52C9DE2BCBF695581718"
    "3995497CEA956AE515D2261898FA051015728E5A8AAAC42DAD33170D04507A33A85521ABDF1CBA64ECFB850458DBEF0A8AEA71575D060C7D"
    "B3970F85A6E1E4C7ABF5AE8CDB0933D71E8C94E04A25619DCEE3D2261AD2EE6BF12FFA06D98A0864D87602733EC86A64521F2B18177B200C"
    "BBE117577A615D6C770988C0BAD946E208E24FA074E5AB3143DB5BFCE0FD108E4B82D120A93AD2CAFFFFFFFFFFFFFFFF";

/* the iPhone's side: 1 = our side took its proof and gave the right one back; *an, *bn: bytes of A and B */
static int phone(struct srp* s, int want_short_A, unsigned* an, unsigned* bn)
{
    mbedtls_mpi N, g, a, A, B, k, x, u, v, t, e, S;
    unsigned char h[64], p[768], Ab[384], Bb[384], K[64], M1[64], M2[64], Ko[64], hn[64], hg[64], hu[64], m[2000], five = 5;
    const unsigned char* Bw = s->B;
    unsigned i, n;
    int r;
    *bn = 384;
    Bw = no_zeros(s->B, bn);
    mbedtls_mpi_init(&N); mbedtls_mpi_init(&g); mbedtls_mpi_init(&a); mbedtls_mpi_init(&A); mbedtls_mpi_init(&B); mbedtls_mpi_init(&k);
    mbedtls_mpi_init(&x); mbedtls_mpi_init(&u); mbedtls_mpi_init(&v); mbedtls_mpi_init(&t); mbedtls_mpi_init(&e); mbedtls_mpi_init(&S);
    mbedtls_mpi_read_string(&N, 16, N_HEX);
    mbedtls_mpi_lset(&g, 5);
    do {
        cp_random(h, 32);
        mbedtls_mpi_read_binary(&a, h, 32);
        mbedtls_mpi_exp_mod(&A, &g, &a, &N, 0);
        *an = (unsigned)mbedtls_mpi_size(&A);
    } while (want_short_A && *an == 384);
    mbedtls_mpi_write_binary(&A, Ab, *an);
    mbedtls_mpi_read_binary(&B, Bw, *bn);
    mbedtls_mpi_write_binary(&B, Bb, *bn);
    mbedtls_mpi_write_binary(&N, p, 384);
    sha512_of(hn, p, 384, 0, 0);
    mbedtls_mpi_write_binary(&g, p + 384, 384);
    sha512_of(h, p, 768, 0, 0);
    mbedtls_mpi_read_binary(&k, h, 64);
    mbedtls_mpi_write_binary(&A, p, 384);
    mbedtls_mpi_write_binary(&B, p + 384, 384);
    sha512_of(h, p, 768, 0, 0);
    mbedtls_mpi_read_binary(&u, h, 64);
    sha512_of(h, (const unsigned char*)"Pair-Setup:3939", 15, 0, 0);
    sha512_of(h, s->salt, 16, h, 64);
    mbedtls_mpi_read_binary(&x, h, 64);
    mbedtls_mpi_exp_mod(&v, &g, &x, &N, 0);        /* S = (B - k g^x)^(a + u x) */
    mbedtls_mpi_mul_mpi(&t, &k, &v);
    mbedtls_mpi_mod_mpi(&t, &t, &N);
    mbedtls_mpi_add_mpi(&S, &B, &N);
    mbedtls_mpi_sub_mpi(&S, &S, &t);
    mbedtls_mpi_mul_mpi(&e, &u, &x);
    mbedtls_mpi_add_mpi(&e, &e, &a);
    mbedtls_mpi_exp_mod(&S, &S, &e, &N, 0);
    n = (unsigned)mbedtls_mpi_size(&S);
    mbedtls_mpi_write_binary(&S, p, n);
    sha512_of(K, p, n, 0, 0);
    sha512_of(hg, &five, 1, 0, 0);
    for (i = 0; i < 64; ++i)
        hn[i] ^= hg[i];
    sha512_of(hu, (const unsigned char*)"Pair-Setup", 10, 0, 0);
    n = 0;
    memcpy(m, hn, 64); memcpy(m + 64, hu, 64); memcpy(m + 128, s->salt, 16); n = 144;
    memcpy(m + n, Ab, *an); n += *an;
    memcpy(m + n, Bb, *bn); n += *bn;
    memcpy(m + n, K, 64); n += 64;
    sha512_of(M1, m, n, 0, 0);
    r = srp_verify(s, Ab, *an, M1, 64, Ko, M2) == 0 && !memcmp(K, Ko, 64);
    memcpy(m, Ab, *an); memcpy(m + *an, M1, 64); memcpy(m + *an + 64, K, 64);
    sha512_of(h, m, *an + 128, 0, 0);
    r = r && !memcmp(h, M2, 64);
    M1[5] ^= 1;
    if (!srp_verify(s, Ab, *an, M1, 64, Ko, M2))
        r = 0;
    mbedtls_mpi_free(&N); mbedtls_mpi_free(&g); mbedtls_mpi_free(&a); mbedtls_mpi_free(&A); mbedtls_mpi_free(&B); mbedtls_mpi_free(&k);
    mbedtls_mpi_free(&x); mbedtls_mpi_free(&u); mbedtls_mpi_free(&v); mbedtls_mpi_free(&t); mbedtls_mpi_free(&e); mbedtls_mpi_free(&S);
    return r;
}

/* in place of the C library's: what a reader would find between ram_write's write and its cut */
static char g_file[300];
static unsigned g_looked;
int ftruncate(int fd, off_t n)
{
    if (g_file[0]) {
        char c[1200];
        const int m = file_read(g_file, c, sizeof(c) - 1);
        c[m > 0 ? m : 0] = 0;
        ++g_looked;
        if (m < n || strncmp(c, "begin=", 6) || !strstr(c, "end=") || strstr(c, "end=")[4] != c[6] ||
            strspn(strstr(c, "end=") + 5, "\n") != strlen(strstr(c, "end=") + 5)) {
            fprintf(stderr, "WRONG: a reader would find %d bytes: %s\n", m, c);
            bad = 1;
        }
    }
    return (int)syscall(SYS_ftruncate, fd, n);
}

/* the same for file_write: all of the new file has to be on the disk before it takes the old one's place */
static long long g_synced = -1;
static unsigned g_renamed;
int fsync(int fd)
{
    struct stat st;
    g_synced = fstat(fd, &st) ? -1 : (long long)st.st_size;
    return (int)syscall(SYS_fsync, fd);
}
int rename(const char* from, const char* to)
{
    struct stat st;
    ++g_renamed;
    if (stat(from, &st) || g_synced != (long long)st.st_size) {
        fprintf(stderr, "WRONG: a power cut now would leave %lld bytes\n", g_synced);
        bad = 1;
    }
    g_synced = -1;
    return (int)syscall(SYS_renameat, AT_FDCWD, from, AT_FDCWD, to);
}

int main(int argc, char** argv)
{
    struct srp s, s2;
    unsigned an, bn, i;
    char p[300], b[2100], c[2100];
    long long t0;
    struct stat st;
    (void)argc;
    CHECK(!cp_random_init());

    /* pairing: ordinary numbers, an A with a leading zero byte (1 in 256 iPhones' tries), then a B with one */
    CHECK(!srp_start(&s, "Pair-Setup", "3939") && phone(&s, 0, &an, &bn));
    CHECK(phone(&s, 1, &an, &bn) && an < 384);
    for (i = 0; i < 4000; ++i) {
        srp_start(&s, "Pair-Setup", "3939");
        if (!s.B[0])
            break;
    }
    CHECK(!s.B[0] && phone(&s, 0, &an, &bn) && bn < 384);

    /* made ahead: usable, never the same twice, and without srp_ahead a new one */
    srp_ahead();
    srp_ahead();
    CHECK(!srp_next(&s) && phone(&s, 0, &an, &bn));
    CHECK(!srp_next(&s2) && phone(&s2, 0, &an, &bn) && memcmp(s.b, s2.b, 32) && memcmp(s.salt, s2.salt, 16));

    /* a wait against CLOCK_MONOTONIC */
    {
        pthread_cond_t cv;
        pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
        struct timespec until;
        cond_init_mono(&cv);
        pthread_mutex_lock(&m);
        t0 = ms_now();
        deadline_mono(&until, 1100);
        CHECK(until.tv_nsec >= 0 && until.tv_nsec < 1000000000L);
        while (pthread_cond_timedwait(&cv, &m, &until) == 0) {
        }
        CHECK(ms_now() - t0 >= 1090 && ms_now() - t0 < 2500);
        pthread_mutex_unlock(&m);
    }

    /* files: the right content and length, whatever was there before */
    snprintf(p, sizeof(p), "%s/ram-file", argv[1]);
    CHECK(!ram_write(p, "a long first text\n", 18) && !ram_write(p, "ab\n", 3) && file_read(p, b, sizeof(b)) == 3 && !memcmp(b, "ab\n", 3));
    memset(b, 1, sizeof(b));
    CHECK(!ram_write(p, b, 2100) && !ram_write(p, b, 2060) && file_read(p, c, sizeof(c)) == 2060 && !memcmp(b, c, 2060));   /* a picture */
    CHECK(!ram_write(p, b, 100) && file_read(p, c, sizeof(c)) == 100 && !memcmp(b, c, 100));
    flag_set(p, "2\n");
    CHECK(file_read(p, c, sizeof(c)) == 2 && c[0] == '2' && !stat(p, &st) && (st.st_mode & 0777) == 0644);
    flag_set(p, 0);
    CHECK(!stat(p, &st) && st.st_size == 0);
    flag_clear(p);
    CHECK(stat(p, &st));
    /* on the disk */
    snprintf(p, sizeof(p), "%s/disk-file", argv[1]);
    CHECK(!file_write(p, "first\n", 6) && !file_write(p, b, 1000) && g_renamed == 2);
    CHECK(file_read(p, c, sizeof(c)) == 1000 && !memcmp(b, c, 1000));
    /* a reader between the write and the cut: never an empty file, and nothing old behind the last line */
    snprintf(g_file, sizeof(g_file), "%s/ram-nav", argv[1]);
    for (i = 0; i < 20; ++i) {   /* long and short in turn */
        int n = snprintf(b, sizeof(b), "begin=%u\n", i % 10);
        if (i % 2)
            n += snprintf(b + n, sizeof(b) - (unsigned)n, "%0300d\n", 7);
        n += snprintf(b + n, sizeof(b) - (unsigned)n, "end=%u\n", i % 10);
        CHECK(!ram_write(g_file, b, (unsigned)n) && file_read(g_file, c, sizeof(c)) == n && !memcmp(b, c, (unsigned)n));
    }
    CHECK(g_looked == 20);
    g_file[0] = 0;

    /* the log: a file that never gets much larger than its limit, and goes on with the newest lines */
    fflush(stdout);
    {
        const int keep = dup(1);
        const int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        off_t most = 0;
        dup2(fd, 1);
        close(fd);
        setvbuf(stdout, 0, _IOLBF, 0);
        for (i = 0; i < 5000; ++i) {
            say("line %u of a log that would be far too long", i);
            if (!fstat(1, &st) && st.st_size > most)
                most = st.st_size;
        }
        fflush(stdout);
        dup2(keep, 1);
        close(keep);
        CHECK(most >= LOG_MAX && most < LOG_MAX + 8000);
        i = (unsigned)file_read(p, c, sizeof(c) - 1);
        c[i < sizeof(c) ? i : 0] = 0;
        CHECK(strstr(c, "started again") && strstr(c, "started again") - c < 60);
        snprintf(b, sizeof(b), "tail -1 %s | grep -q 'line 4999 '", p);
        CHECK(system(b) == 0);
    }
    if (!bad)
        printf("SRP, clock, RAM files, log limit: OK\n");
    return bad;
}
