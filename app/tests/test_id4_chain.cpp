// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// iDrive 4, wireless start: what happens after our Bluetooth helper has accepted the phone, with the real code and
// only the car faked. The hotspot file the helper writes -> the daemon's AP settings (with `ifconfig uap0` as QNX
// prints it) -> the handshake over a serial-like device set up as main.cpp sets up /dev/nbtaa0, in each of the three
// handshake modes, with the phone's bytes arriving one at a time -> the link kept open -> the phone's TCP connection
// accepted by the listener on the hotspot's address.
#include "id4_bt.hpp"
#include "tcp_server.hpp"
#include "wireless_setup.hpp"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <pthread.h>
#include <pty.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <termios.h>
#include <unistd.h>
#include <string>
#include <vector>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

// ---- the car's `ifconfig uap0`, as QNX 6.5 (io-pkt) prints it ------------------------------------------------------
static std::string g_ip;   // the hotspot's address in this test: this machine's own, so the phone can reach it
static const char kMac[] = "02:ab:cd:00:01:7c";
extern "C" FILE* popen(const char* cmd, const char*) {
    std::string out;
    if (strstr(cmd, "ifconfig") && strstr(cmd, "uap0"))
        out = "uap0: flags=8843<UP,BROADCAST,RUNNING,SIMPLEX,MULTICAST> mtu 1500\n"
              "\taddress: " + std::string(kMac) + "\n"
              "\tmedia: IEEE802.11 autoselect hostap\n"
              "\tstatus: active\n"
              "\tinet " + g_ip + " netmask 0xffffff00 broadcast 172.16.222.255\n";
    return fmemopen(strdup(out.c_str()), out.size() + 1, "r");   // leaks a few bytes per call: a test
}
extern "C" int pclose(FILE* f) { return fclose(f); }

// ---- main.cpp's set-up of the link (wirelessThread) ----------------------------------------------------------------
static void rawLink(int fd) {
    struct termios tio;
    if (tcgetattr(fd, &tio) != 0) return;
    tio.c_iflag = 0;
    tio.c_oflag = 0;
    tio.c_lflag = 0;
    tio.c_cflag &= ~(CSIZE | PARENB);
    tio.c_cflag |= CS8 | CREAD | CLOCAL;
    for (int i = 0; i < NCCS; ++i) tio.c_cc[i] = 0;
    tio.c_cc[VMIN] = 1;
    tio.c_cc[VTIME] = 0;
    tcsetattr(fd, TCSANOW, &tio);
}

// ---- the phone -----------------------------------------------------------------------------------------------------
struct Phone {
    int fd;
    int mode;
    std::string ip, ssid, key, bssid;
    uint64_t port, security, apType;
    bool gotStart, gotInfo, gotPong;
};

static bool readExact(int fd, uint8_t* b, size_t n) {
    size_t got = 0;
    while (got < n) {
        ssize_t r = read(fd, b + got, n - got);
        if (r <= 0) { if (r < 0 && errno == EINTR) continue; return false; }
        got += (size_t)r;
    }
    return true;
}
static bool readFrame(int fd, uint16_t& id, std::vector<uint8_t>& pl) {
    uint8_t h[4];
    if (!readExact(fd, h, 4)) return false;
    id = (uint16_t)((h[2] << 8) | h[3]);
    pl.resize((size_t)((h[0] << 8) | h[1]));
    return pl.empty() || readExact(fd, &pl[0], pl.size());
}
static void slowWrite(int fd, const std::vector<uint8_t>& f) {   // a byte at a time, like a slow radio link
    for (size_t i = 0; i < f.size(); ++i) { if (write(fd, &f[i], 1) != 1) return; usleep(300); }
}
static std::string str(const std::vector<uint8_t>& p, int field) {   // a length-delimited field
    for (size_t i = 0; i + 1 < p.size();) {
        int tag = p[i] >> 3, wt = p[i] & 7;
        ++i;
        uint64_t v = 0;
        for (int s = 0; i < p.size(); s += 7) { v |= (uint64_t)(p[i] & 0x7f) << s; if (!(p[i++] & 0x80)) break; }
        if (wt == 2) { if (tag == field) return std::string(p.begin() + i, p.begin() + i + v); i += v; }
    }
    return "";
}

static void* phoneMain(void* a) {
    Phone& ph = *(Phone*)a;
    uint16_t id;
    std::vector<uint8_t> pl;
    bool asked = false;
    while (!ph.gotInfo || !ph.gotStart) {
        if (!readFrame(ph.fd, id, pl)) return NULL;
        if (id == nbt::wpp::kWifiVersionRequest) {
            std::vector<uint8_t> v;
            nbt::wpp::putInt(v, 1, 1);
            slowWrite(ph.fd, nbt::wpp::frame(nbt::wpp::kWifiVersionResponse, v));
        } else if (id == nbt::wpp::kWifiStartRequest) {
            ph.gotStart = true;
            ph.ip = str(pl, 1);
            nbt::wpp::findVarintField(&pl[0], pl.size(), 2, ph.port);
            if (!ph.gotInfo && !asked) {   // as Android does: ask for the network
                asked = true;
                slowWrite(ph.fd, nbt::wpp::frame(nbt::wpp::kWifiInfoRequest, std::vector<uint8_t>()));
            }
        } else if (id == nbt::wpp::kWifiInfoResponse) {
            ph.gotInfo = true;
            ph.ssid = str(pl, 1);
            ph.key = str(pl, 2);
            ph.bssid = str(pl, 3);
            nbt::wpp::findVarintField(&pl[0], pl.size(), 4, ph.security);
            nbt::wpp::findVarintField(&pl[0], pl.size(), 5, ph.apType);
        }
    }
    std::vector<uint8_t> s;   // WifiStartResponse: ip, port, status 0
    nbt::wpp::putString(s, 1, ph.ip);
    nbt::wpp::putInt(s, 2, ph.port);
    nbt::wpp::putInt(s, 3, 0);
    slowWrite(ph.fd, nbt::wpp::frame(7, s));
    usleep(200000);   // joins the hotspot, then says so: WifiConnectionStatus 0
    std::vector<uint8_t> c;
    nbt::wpp::putInt(c, 1, 0);
    slowWrite(ph.fd, nbt::wpp::frame(6, c));
    return NULL;
}

// After the handshake: a ping while the phone joins the hotspot. The daemon has to keep answering.
static volatile int g_pongBytes = 0;   // set by pingMain once the whole answer is in
static bool pongSent(const Phone&) { return g_pongBytes != 0; }
static void* pingMain(void* a) {
    Phone& ph = *(Phone*)a;
    std::vector<uint8_t> p;
    nbt::wpp::putInt(p, 1, 0x11130d0aULL);   // bytes a line discipline would eat or change
    slowWrite(ph.fd, nbt::wpp::frame(8, p));
    uint16_t id;
    std::vector<uint8_t> pl;
    while (readFrame(ph.fd, id, pl) && id != 9) {}   // an answer to an earlier question may come first
    ph.gotPong = id == 9 && pl == p;
    g_pongBytes = 1;
    return NULL;
}

// ---- the TCP part --------------------------------------------------------------------------------------------------
static volatile int g_accepted = -1;
static void onClient(int fd, void*) { g_accepted = fd; }

static std::string ownAddress() {
    struct ifaddrs* l = NULL;
    std::string r;
    if (getifaddrs(&l) != 0) return r;
    for (struct ifaddrs* i = l; i && r.empty(); i = i->ifa_next) {
        if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET) continue;
        char b[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &((struct sockaddr_in*)i->ifa_addr)->sin_addr, b, sizeof(b));
        if (strncmp(b, "127.", 4)) r = b;
    }
    freeifaddrs(l);
    return r;
}

int main() {
    g_ip = ownAddress();
    if (g_ip.empty()) { printf("no network address on this machine\n"); return 1; }
    setenv("NBT_WIRELESS", "1", 1);   // what aa.sh start bt sets
    setenv("NBT_ALT_WIFI", "CARPLAY", 1);
    setenv("NBT_AP_IF", "uap0", 1);
    setenv("NBT_AP_IP", g_ip.c_str(), 1);
    unsetenv("NBT_AP_BSSID");
    const uint16_t port = 18100;   // 8100 on the car

    // 1. The file our helper writes, read the way the daemon reads it (NBT_AP_CFG).
    const char* cfg = "t_id4_chain_ap.cfg";
    FILE* f = fopen(cfg, "w");
    fputs(nbt::id4ApCfgText("NBT-AA-2F7C", "x9#Kq;=7 pW$2&z\"").c_str(), f);
    fclose(f);
    nbt::ApInfo ap;
    CHECK(nbt::loadCarPlayApConfig(cfg, ap, true));
    unlink(cfg);
    CHECK(ap.ssid == "NBT-AA-2F7C" && ap.key == "x9#Kq;=7 pW$2&z\"" && ap.security == 8 && ap.apType == 1);
    nbt::fillApNetworkInfo("uap0", ap);
    CHECK(ap.ip == g_ip);
    CHECK(ap.bssid == "02:AB:CD:00:01:7C");

    // 2. The listener, as the daemon starts it.
    nbt::TcpServer srv(port);
    srv.setConnectionCallback(onClient, NULL);
    CHECK(srv.start());

    for (int mode = 0; mode < 3; ++mode) {
        int phoneEnd, carEnd;
        CHECK(openpty(&phoneEnd, &carEnd, NULL, NULL, NULL) == 0);
        rawLink(carEnd);
        struct termios t;   // the phone's side passes bytes untouched too
        tcgetattr(phoneEnd, &t);
        cfmakeraw(&t);
        tcsetattr(phoneEnd, TCSANOW, &t);
        Phone ph = Phone();
        ph.fd = phoneEnd;
        ph.mode = mode;
        pthread_t th;
        pthread_create(&th, NULL, phoneMain, &ph);
        const bool ok = nbt::runWirelessHandshake(carEnd, ap, port, 10000, mode);
        pthread_join(th, NULL);
        printf("mode %d: handshake %s, phone got ip=%s port=%llu ssid=%s bssid=%s security=%llu type=%llu\n", mode,
               ok ? "ok" : "FAILED", ph.ip.c_str(), (unsigned long long)ph.port, ph.ssid.c_str(), ph.bssid.c_str(),
               (unsigned long long)ph.security, (unsigned long long)ph.apType);
        CHECK(ok);
        CHECK(ph.gotStart && ph.ip == g_ip && ph.port == port);
        CHECK(ph.gotInfo && ph.ssid == ap.ssid && ph.key == ap.key && ph.bssid == "02:AB:CD:00:01:7C");
        CHECK(ph.security == 8 && ph.apType == 1);

        // 3. The link stays up and answered while the phone joins.
        g_pongBytes = 0;
        pthread_create(&th, NULL, pingMain, &ph);
        for (int i = 0; i < 100 && !pongSent(ph); ++i) CHECK(nbt::wppService(carEnd, 100, ap, port));
        pthread_join(th, NULL);
        CHECK(ph.gotPong);

        // 4. The phone connects over the hotspot, from inside its network.
        g_accepted = -1;
        // Android Auto switched off (aa.sh stop while CarPlay goes on): the phone is turned away, mode 1 only
        setenv("NBT_AA_SWITCH", mode == 1 ? "t_id4_chain_no_such_switch" : "/dev/null", 1);
        int s = socket(AF_INET, SOCK_STREAM, 0);
        struct sockaddr_in a;
        memset(&a, 0, sizeof(a));
        a.sin_family = AF_INET;
        a.sin_port = htons(port);
        inet_aton(ph.ip.c_str(), &a.sin_addr);
        CHECK(connect(s, (struct sockaddr*)&a, sizeof(a)) == 0);
        if (mode == 1) {
            char c;
            CHECK(recv(s, &c, 1, 0) <= 0 && g_accepted < 0);
            close(s);
            setenv("NBT_AA_SWITCH", "/dev/null", 1);   // and on again
            s = socket(AF_INET, SOCK_STREAM, 0);
            CHECK(connect(s, (struct sockaddr*)&a, sizeof(a)) == 0);
        }
        for (int i = 0; i < 50 && g_accepted < 0; ++i) usleep(100000);
        CHECK(g_accepted >= 0);
        if (g_accepted >= 0) close(g_accepted);
        close(s);
        srv.notifySessionEnded();

        // 5. The phone drops Bluetooth: the daemon sees the link end.
        close(phoneEnd);
        bool alive = true;
        for (int i = 0; i < 5 && alive; ++i) alive = nbt::wppService(carEnd, 300, ap, port);
        CHECK(!alive);
        close(carEnd);
    }
    srv.stop();
    printf(g_fail ? "test_id4_chain: %d FAILED\n" : "test_id4_chain: OK\n", g_fail);
    return g_fail ? 1 : 0;
}
