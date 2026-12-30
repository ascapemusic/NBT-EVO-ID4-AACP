// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// The real Android Auto session and TLS against a phone with a certificate that Google did not sign: over Wi-Fi the session
// tells the phone and ends; by cable, or with NBT_AA_ANY_PHONE=1, it goes on.
#include "aa_session.hpp"
#include <assert.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/socket.h>
#include <unistd.h>

static X509* g_cert;
static EVP_PKEY* g_key;
static int g_ended;
static void onEnded(void*) { __sync_fetch_and_add(&g_ended, 1); }

static bool readN(int fd, uint8_t* p, size_t n) {
    while (n) {
        const ssize_t r = read(fd, p, n);
        if (r <= 0) return false;
        p += r;
        n -= (size_t)r;
    }
    return true;
}

// The ids of the plain messages the car sends, one letter each: h handshake, A AuthComplete; "." the car closed the connection.
static std::string meet(bool cable) {
    int sv[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
    const char* const step = "/tmp/test_session_phone.step";
    setenv("NBT_STEP_FILE", step, 1);
    nbt::AASession s;
    s.setDisconnectCallback(&onEnded, NULL);
    s.setCable(cable);
    const int before = __sync_fetch_and_add(&g_ended, 0);
    assert(s.start(sv[0]));
    uint8_t b[20000];
    assert(readN(sv[1], b, 12));   // VersionRequest: 4 + 8, answered with 1.6, status 0
    const uint8_t version[] = { 0, 3, 0, 8, 0, 2, 0, 1, 0, 6, 0, 0 };
    assert(write(sv[1], version, sizeof(version)) == (ssize_t)sizeof(version));

    SSL_CTX* c = SSL_CTX_new(TLS_server_method());
    SSL_CTX_use_certificate(c, g_cert);
    SSL_CTX_use_PrivateKey(c, g_key);
    SSL* phone = SSL_new(c);
    BIO *in = BIO_new(BIO_s_mem()), *out = BIO_new(BIO_s_mem());
    SSL_set_bio(phone, in, out);
    SSL_set_accept_state(phone);
    std::string seen;
    for (;;) {
        if (!readN(sv[1], b, 4)) { seen += '.'; break; }
        const size_t n = (size_t)(b[2] << 8 | b[3]);
        assert(n >= 2 && readN(sv[1], b, n));
        if (b[0] != 0) continue;
        if (b[1] == 4) { seen += 'A'; break; }
        assert(b[1] == 3);
        seen += 'h';
        BIO_write(in, b + 2, (int)n - 2);
        SSL_do_handshake(phone);
        const int m = BIO_read(out, b + 6, sizeof(b) - 6);
        if (m <= 0) continue;
        b[0] = 0; b[1] = 3; b[2] = (uint8_t)((m + 2) >> 8); b[3] = (uint8_t)(m + 2); b[4] = 0; b[5] = 3;
        assert(write(sv[1], b, (size_t)m + 6) == m + 6);
    }
    char text[81] = "";
    FILE* f = fopen(step, "r");
    if (f) { if (!fread(text, 1, 80, f)) text[0] = 0; fclose(f); }
    if (seen[seen.size() - 1] == '.') {
        for (int i = 0; i < 400 && __sync_fetch_and_add(&g_ended, 0) == before; ++i) usleep(5000);
        assert(__sync_fetch_and_add(&g_ended, 0) == before + 1);           // the program hears of the end
        assert(strstr(text, "Android Auto: this phone is not accepted"));   // and the driver
    }
    s.stop();
    close(sv[1]);
    SSL_free(phone);
    SSL_CTX_free(c);
    unlink(step);
    return seen;
}

int main() {
    alarm(30);
    signal(SIGPIPE, SIG_IGN);
    EVP_PKEY_CTX* k = EVP_PKEY_CTX_new_id(EVP_PKEY_RSA, NULL);
    EVP_PKEY_keygen_init(k);
    EVP_PKEY_CTX_set_rsa_keygen_bits(k, 2048);
    EVP_PKEY_keygen(k, &g_key);
    EVP_PKEY_CTX_free(k);
    g_cert = X509_new();
    X509_gmtime_adj(X509_getm_notBefore(g_cert), -86400);
    X509_gmtime_adj(X509_getm_notAfter(g_cert), 86400);
    X509_NAME_add_entry_by_txt(X509_get_subject_name(g_cert), "O", MBSTRING_ASC, (const unsigned char*)"CarService", -1, -1, 0);
    X509_set_issuer_name(g_cert, X509_get_subject_name(g_cert));
    X509_set_pubkey(g_cert, g_key);
    X509_sign(g_cert, g_key, EVP_sha256());

    unsetenv("NBT_AA_ANY_PHONE");
    const std::string air = meet(false), cable = meet(true);
    setenv("NBT_AA_ANY_PHONE", "1", 1);
    const std::string any = meet(false);
    printf("Wi-Fi %s, cable %s, NBT_AA_ANY_PHONE=1 %s\n", air.c_str(), cable.c_str(), any.c_str());
    assert(air == "hh.");     // ClientHello, the alert, closed
    assert(cable == "hhA" && any == "hhA");
    printf("test_session_phone OK\n");
    return 0;
}
