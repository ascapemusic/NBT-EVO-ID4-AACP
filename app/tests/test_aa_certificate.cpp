// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Host test of the check of the phone's certificate (src/aa_cryptor.cpp): a pretend phone, a TLS server in memory, shows
// certificates that are good, foreign, out of date or a head unit's, and AACryptor takes or refuses them.
#include "../src/aa_cryptor.cpp"
#include <openssl/x509v3.h>
#include <string>

typedef std::vector<uint8_t> Bytes;
static int g_failed;
static void check(bool ok, const char* what) {
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++g_failed;
}

struct Id { X509* cert; EVP_PKEY* key; };

static EVP_PKEY* newKey() {
    EVP_PKEY* k = NULL;
    EVP_PKEY_CTX* c = EVP_PKEY_CTX_new_id(EVP_PKEY_RSA, NULL);
    EVP_PKEY_keygen_init(c);
    EVP_PKEY_CTX_set_rsa_keygen_bits(c, 2048);
    EVP_PKEY_keygen(c, &k);
    EVP_PKEY_CTX_free(c);
    return k;
}

static void extension(X509* x, int nid, const char* value) {
    X509_EXTENSION* e = X509V3_EXT_conf_nid(NULL, NULL, nid, value);
    X509_add_ext(x, e, -1);
    X509_EXTENSION_free(e);
}

// A certificate for `org`, by `by` (NULL: by itself), valid from day `from` to day `to` from now.
static Id make(const char* org, const Id* by, bool ca, int from = -10, int to = 10, const char* usage = NULL) {
    static long serial = 100;
    Id i;
    i.key = newKey();
    i.cert = X509_new();
    X509_set_version(i.cert, 2);
    ASN1_INTEGER_set(X509_get_serialNumber(i.cert), ++serial);
    X509_gmtime_adj(X509_getm_notBefore(i.cert), from * 86400L);
    X509_gmtime_adj(X509_getm_notAfter(i.cert), to * 86400L);
    X509_NAME_add_entry_by_txt(X509_get_subject_name(i.cert), "O", MBSTRING_ASC, (const unsigned char*)org, -1, -1, 0);
    X509_set_issuer_name(i.cert, X509_get_subject_name(by ? by->cert : i.cert));
    X509_set_pubkey(i.cert, i.key);
    if (ca) extension(i.cert, NID_basic_constraints, "critical,CA:TRUE");
    if (usage) extension(i.cert, NID_ext_key_usage, usage);
    X509_sign(i.cert, by ? by->key : i.key, EVP_sha256());
    return i;
}

static std::string pem(X509* x) {
    BIO* b = BIO_new(BIO_s_mem());
    PEM_write_bio_X509(b, x);
    char* p;
    const long n = BIO_get_mem_data(b, &p);
    const std::string s(p, n);
    BIO_free(b);
    return s;
}

enum Result { kTaken, kRefused, kNothing };

// The handshake with a phone that shows `me` and, behind it, `above`. After it one message each way, or the phone's alert.
static Result meet(const Id& me, X509* above, bool any = false, bool twice = false) {
    SSL_CTX* c = SSL_CTX_new(TLS_server_method());
    SSL_CTX_set_security_level(c, 0);
    SSL_CTX_use_certificate(c, me.cert);
    SSL_CTX_use_PrivateKey(c, me.key);
    if (above) { X509_up_ref(above); SSL_CTX_add_extra_chain_cert(c, above); }
    nbt::AACryptor car;
    Result r = kNothing;
    for (int run = 0; run < (twice ? 2 : 1); ++run) {
        SSL* phone = SSL_new(c);
        BIO *in = BIO_new(BIO_s_mem()), *out = BIO_new(BIO_s_mem());
        SSL_set_bio(phone, in, out);
        SSL_set_accept_state(phone);
        car.setAnyPeer(any);
        Bytes to;
        r = kNothing;
        if (!car.init() || !car.startHandshake(to)) break;
        for (int k = 0; k < 10 && !car.isHandshakeComplete() && !car.refused(); ++k) {
            if (!to.empty()) BIO_write(in, &to[0], (int)to.size());
            SSL_do_handshake(phone);
            uint8_t buf[16384];
            const int n = BIO_read(out, buf, sizeof(buf));
            if (n <= 0) break;
            car.processHandshakeData(buf, n, to);
        }
        if (car.refused()) {
            Bytes enc;
            const uint8_t hi[] = { 1, 2 };
            r = !car.isHandshakeComplete() && !car.encrypt(hi, 2, enc) && !to.empty() ? kRefused : kNothing;   // and the phone is told
        } else if (car.isHandshakeComplete()) {
            if (!to.empty()) BIO_write(in, &to[0], (int)to.size());
            SSL_do_handshake(phone);
            Bytes enc, dec;
            const uint8_t hi[] = { 7, 8, 9 };
            uint8_t got[16], buf[4096];
            if (car.encrypt(hi, 3, enc)) BIO_write(in, &enc[0], (int)enc.size());
            const bool there = SSL_read(phone, got, sizeof(got)) == 3 && !memcmp(got, hi, 3);
            SSL_write(phone, hi, 3);
            const int n = BIO_read(out, buf, sizeof(buf));
            r = there && n > 0 && car.decrypt(buf, n, dec) && dec == Bytes(hi, hi + 3) ? kTaken : kNothing;
        }
        SSL_free(phone);
        if (r != kTaken) break;
    }
    SSL_CTX_free(c);
    return r;
}

int main() {
    const char* const google = "Google Automotive Link";
    const char* const real = kPhoneRootPem;
    BIO* b = BIO_new_mem_buf(const_cast<char*>(real), -1);
    X509* realRoot = PEM_read_bio_X509(b, NULL, NULL, NULL);
    BIO_free(b);
    Id unit;   // the head unit's own certificate and key: what anybody can have
    b = BIO_new_mem_buf(const_cast<char*>(kHeadUnitCertPem), -1);
    unit.cert = PEM_read_bio_X509(b, NULL, NULL, NULL);
    BIO_free(b);
    b = BIO_new_mem_buf(const_cast<char*>(kHeadUnitKeyPem), -1);
    unit.key = PEM_read_bio_PrivateKey(b, NULL, NULL, NULL);
    BIO_free(b);

    printf("-- with the real root\n");
    check(X509_verify(unit.cert, X509_get0_pubkey(realRoot)) == 1, "the root in the program is the one that signed our own certificate");
    check(meet(unit, realRoot) == kRefused, "a head unit's certificate, signed by the real root: refused");
    const Id byUnit = make("CarService", &unit, false);
    check(meet(byUnit, unit.cert) == kRefused, "a certificate made with the head unit's public key pair: refused");

    printf("-- with a root of the test\n");
    const Id root = make(google, NULL, true, -4000, 4000), other = make(google, NULL, true, -4000, 4000);
    const std::string text = pem(root.cert);
    kPhoneRootPem = text.c_str();
    const Id good = make("CarService", &root, false);
    check(meet(good, root.cert) == kTaken, "a phone's certificate, with the root behind it as phones send it: taken");
    check(meet(good, NULL) == kTaken, "the same without the root: taken");
    check(meet(good, root.cert, false, true) == kTaken, "and in the next session again");
    check(meet(make("CarService", &root, false, -900, -300), root.cert) == kTaken, "out of date: taken");
    check(meet(make("CarService", &root, false, 5000, 6000), root.cert) == kTaken, "not valid yet (the car's clock is in 2000): taken");
    check(meet(make("Something New", &root, false), root.cert) == kTaken, "another name, signed by the root: taken");
    check(meet(make("CarService", NULL, false), NULL) == kRefused, "signed by itself: refused");
    check(meet(make("CarService", &other, false), other.cert) == kRefused, "signed by a root that only has the same name: refused");
    check(meet(make("CarService", &other, false, -900, -300), other.cert) == kRefused, "the same, out of date: refused");
    check(meet(make("CarService", &good, false), good.cert) == kRefused, "signed with a phone's certificate: refused");
    check(meet(make("CarService", &root, false, -10, 10, "clientAuth"), root.cert) == kRefused, "for another use: refused");
    check(meet(make("JVC Kenwood", &root, false), root.cert) == kRefused, "the other public head unit's name: refused");

    printf("-- one that is no phone\n");
    {
        nbt::AACryptor car;
        Bytes to, junk(1000, 0x41);
        check(car.init() && car.startHandshake(to), "started");
        car.processHandshakeData(&junk[0], junk.size(), to);
        check(car.failed() && !car.isHandshakeComplete(), "no TLS at all: over at once");
        check(!car.processHandshakeData(&junk[0], junk.size(), to), "and nothing more is taken");
        nbt::AACryptor slow;   // the head of a record that never ends, a byte each
        const uint8_t head[] = { 22, 3, 3, 0x40, 0 }, part[1000] = { 2, 0xff, 0xff, 0xff };
        size_t n = 0;
        check(slow.init() && slow.startHandshake(to), "started");
        for (int i = 0; i < 400 && !slow.failed(); ++i) {
            if (i % 16 == 0) { slow.processHandshakeData(head, sizeof(head), to); n += sizeof(head); }
            slow.processHandshakeData(part, sizeof(part), to); n += sizeof(part);
        }
        check(slow.failed() && n <= 70000, "a handshake without end: over after 64 KB at the latest");
    }

    printf("-- by cable\n");
    check(meet(make("CarService", NULL, false), NULL, true) == kTaken, "an adapter with a certificate of its own: taken");
    check(meet(good, root.cert, true) == kTaken, "a phone: taken");
    printf("test_aa_certificate %s\n", g_failed ? "FAILED" : "OK");
    return g_failed ? 1 : 0;
}
