// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// GCF client for the factory connection manager - see gcf_client.hpp.
#include "gcf_client.hpp"

#include <ctype.h>
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

namespace nbt {

// ---------------------------------------------------------------- reply parsing
bool gcfField(const std::string& msg, const std::string& key, std::string& value) {
    size_t pos = 0;
    while ((pos = msg.find(key + "=", pos)) != std::string::npos) {
        if (pos > 0) {
            char b = msg[pos - 1];
            if (b != ' ' && b != '{' && b != ',' && b != ';' && b != '[') { pos += key.size(); continue; }
        }
        size_t v = pos + key.size() + 1, e = v;
        if (e < msg.size() && msg[e] == '\'') {
            ++e;
            while (e < msg.size() && msg[e] != '\'') ++e;
            if (e < msg.size()) ++e;
        } else if (e < msg.size() && (msg[e] == '{' || msg[e] == '[')) {
            int depth = 0;
            bool inq = false;
            for (; e < msg.size(); ++e) {
                char c = msg[e];
                if (c == '\'') inq = !inq;
                if (inq) continue;
                if (c == '{' || c == '[') ++depth;
                if (c == '}' || c == ']') { if (--depth == 0) { ++e; break; } }
            }
        } else {
            while (e < msg.size() && msg[e] != ' ' && msg[e] != ',' && msg[e] != ';' && msg[e] != '}' && msg[e] != ']')
                ++e;
        }
        value = msg.substr(v, e - v);
        return true;
    }
    return false;
}

int gcfResult(const std::string& msg) {
    std::string r;
    return gcfField(msg, "result", r) ? atoi(r.c_str()) : -9999;
}

// The number after "<me>:", "" without one.
static std::string gcfSeq(const std::string& msg, const std::string& me) {
    const size_t at = msg.find(me + ":");
    if (at == std::string::npos) return "";
    const size_t a = at + me.size() + 1;
    size_t e = a;
    while (e < msg.size() && msg[e] >= '0' && msg[e] <= '9') ++e;
    return msg.substr(a, e - a);
}

bool gcfAnswers(const std::string& msg, const std::string& me, const std::string& seq, const std::string& method) {
    if (msg.compare(0, 4, "CALL") == 0) return false;
    const std::string tag = me + ":" + seq;
    if (msg.find(tag + " ") != std::string::npos || msg.find(tag + ";") != std::string::npos) return true;
    if (!gcfSeq(msg, me).empty()) return false;
    return msg.compare(0, 4, "EVNT") != 0 && msg.find(method) != std::string::npos && msg.find(me) != std::string::npos;
}

bool gcfWhole(const std::string& msg, const std::string& key) {
    std::string v;
    if (!gcfField(msg, key, v)) return false;
    // each text in it ends where the list goes on, and after all of it comes the next name=
    const bool list = !v.empty() && v[0] == '{';
    for (size_t a = 0; list && (a = v.find('\'', a)) != std::string::npos;) {
        const size_t e = v.find('\'', a + 1);
        if (e == std::string::npos) return false;
        a = v.find_first_not_of(' ', e + 1);
        if (a == std::string::npos || (v[a] != ',' && v[a] != '}')) return false;
    }
    size_t p = msg.find(key + "=" + v) + key.size() + 1 + v.size();
    if (p >= msg.size()) return false;
    if (msg[p] == ';') return true;
    if (msg[p] != ' ') return false;
    p = msg.find_first_not_of(' ', p);
    if (p == std::string::npos) return false;
    const size_t w = p;
    while (p < msg.size() && (isalnum((unsigned char)msg[p]) || msg[p] == '_')) ++p;
    return msg[w] == ';' || (p > w && p < msg.size() && msg[p] == '=');
}

std::string gcfUnquote(const std::string& v) {
    if (v.size() >= 2 && v[0] == '\'' && v[v.size() - 1] == '\'') return v.substr(1, v.size() - 2);
    return v;
}

// ---------------------------------------------------------------- transport (libsac.so)
namespace {
typedef void* (*sss_open_t)(const char*, int);
typedef int (*sss_write_t)(void*, const char*, unsigned);
typedef int (*sss_read_t)(void*, char*, unsigned, unsigned*);
typedef int (*sss_close_t)(void*);
sss_open_t p_open;
sss_write_t p_write;
sss_read_t p_read;
sss_close_t p_close;   // may be missing
void* g_h;

pthread_mutex_t g_mx = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t g_cv;   // on CLOCK_MONOTONIC: before the reader starts
std::vector<std::string> g_inbox;
bool g_readerDead;

double nowSec() {
    struct timespec ts;   // not the wall clock: the car sets that one while we wait
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

void* readerMain(void* h) {
    std::vector<char> buf(65536);
    for (;;) {
        unsigned len = 0;
        int r = p_read(h, &buf[0], (unsigned)buf.size() - 1, &len);
        if (r <= 0) break;
        unsigned n = (unsigned)r < buf.size() - 1 ? (unsigned)r : (unsigned)buf.size() - 1;
        if (len && len < n) n = len;
        std::string msg(&buf[0], n);
        while (!msg.empty() && msg[msg.size() - 1] == '\0') msg.erase(msg.size() - 1);
        pthread_mutex_lock(&g_mx);
        g_inbox.push_back(msg);
        pthread_cond_signal(&g_cv);
        pthread_mutex_unlock(&g_mx);
    }
    pthread_mutex_lock(&g_mx);
    if (h == g_h) g_readerDead = true;   // not one of a connection given up before
    pthread_cond_signal(&g_cv);
    pthread_mutex_unlock(&g_mx);
    return NULL;
}

bool nextMsg(double sec, std::string& out) {
    double deadline = nowSec() + sec;
    pthread_mutex_lock(&g_mx);
    while (g_inbox.empty() && !g_readerDead) {
        double left = deadline - nowSec();
        if (left <= 0) break;
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        long ns = ts.tv_nsec + (long)((left - (long)left) * 1e9);
        ts.tv_sec += (time_t)left + ns / 1000000000L;
        ts.tv_nsec = ns % 1000000000L;
        pthread_cond_timedwait(&g_cv, &g_mx, &ts);
    }
    bool got = !g_inbox.empty();
    if (got) { out = g_inbox.front(); g_inbox.erase(g_inbox.begin()); }
    const bool dead = g_readerDead;
    pthread_mutex_unlock(&g_mx);
    const double left = deadline - nowSec();   // or the caller's loop takes a whole processor
    if (!got && dead && left > 0) usleep((useconds_t)((left < 0.5 ? left : 0.5) * 1e6));
    return got;
}

bool sendFrame(const std::string& f) {
    int w = p_write(g_h, f.c_str(), (unsigned)f.size());
    return w == (int)f.size();
}
} // namespace

GcfClient::GcfClient() : seq_(1) {}

bool GcfClient::open(const char* name, std::string& why) {
    // Plain names: found through LD_LIBRARY_PATH=/opt/conn/lib (set by whoever started us).
    void* sac = NULL;
    const int modes[2] = {RTLD_NOW | RTLD_GLOBAL, RTLD_LAZY | RTLD_GLOBAL};
    for (int m = 0; m < 2 && !sac; ++m) {
        if (!dlopen("libtools_common.so", modes[m])) { why = std::string("libtools_common.so: ") + dlerror(); continue; }
        dlopen("libparsercreator.so", modes[m]);
        sac = dlopen("libsac.so", modes[m]);
        if (!sac) why = std::string("libsac.so: ") + dlerror();
    }
    if (!sac) return false;
    p_open = (sss_open_t)dlsym(sac, "sss_open");
    p_write = (sss_write_t)dlsym(sac, "sss_write");
    p_read = (sss_read_t)dlsym(sac, "sss_read");
    if (!p_open || !p_write || !p_read) { why = "libsac.so has no sss_open/sss_write/sss_read"; return false; }
    p_close = (sss_close_t)dlsym(sac, "sss_close");
    pthread_condattr_t attr;
    pthread_condattr_init(&attr);
    pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
    pthread_cond_init(&g_cv, &attr);
    pthread_condattr_destroy(&attr);
    char me[64];
    snprintf(me, sizeof(me), "%s_%d", name, (int)getpid());
    me_ = me;
    return connect(why);
}

bool GcfClient::dead() const {
    pthread_mutex_lock(&g_mx);
    const bool d = g_readerDead && g_inbox.empty();
    pthread_mutex_unlock(&g_mx);
    return d;
}

bool GcfClient::reopen(std::string& why) {
    if (!dead()) return true;
    if (g_h && p_close) p_close(g_h);
    pthread_mutex_lock(&g_mx);
    g_h = NULL;
    pthread_mutex_unlock(&g_mx);
    events_.clear();
    late_.clear();
    return connect(why);
}

bool GcfClient::connect(std::string& why) {
    void* const h = p_open("/dev/scp_pss", 0);
    pthread_mutex_lock(&g_mx);
    g_h = h;
    g_readerDead = !h;
    pthread_mutex_unlock(&g_mx);
    if (!g_h) { why = std::string("sss_open(/dev/scp_pss) failed: ") + strerror(errno); return false; }
    pthread_t t;
    if (pthread_create(&t, NULL, readerMain, g_h) != 0) {
        g_readerDead = true;
        why = "cannot start the reply reader";
        return false;
    }
    pthread_detach(t);
    if (!sendFrame("CTRL REGS " + me_ + " GCF_Version='1.0' INFO='' VERSION='' CONFIG={  };") ||
        !sendFrame("CTRL REGA " + me_ + " ADDR=" + me_ + ";") || !sendFrame("CTRL REGF " + me_ + " ;")) {
        why = "registration write failed";
        pthread_mutex_lock(&g_mx);
        g_readerDead = true;   // reopen() has to start anew
        pthread_mutex_unlock(&g_mx);
        return false;
    }
    std::string m;
    while (nextMsg(0.5, m)) {}   // CTRL CNFG GCFROUTER MODE=STANDARD;
    if (dead()) { why = "the router closed the connection at once"; return false; }
    return true;
}

std::string GcfClient::call(const std::string& method, const std::string& params, int timeoutSec) {
    if (!g_h || dead()) return "";
    char seq[16];
    snprintf(seq, sizeof(seq), "%u", seq_++);
    const std::string tag = me_ + ":" + seq;
    if (!sendFrame("CALL " + tag + " " + method + (params.empty() ? " ;" : " " + params + ";"))) return "";
    double deadline = nowSec() + timeoutSec;
    std::string m;
    while (nowSec() < deadline) {
        if (!nextMsg(deadline - nowSec(), m)) break;
        if (gcfAnswers(m, me_, seq, method)) return m;
        keepLate(m);
        if (m.compare(0, 5, "EVNT ") == 0 && events_.size() < 64) events_.push_back(m);
    }
    return "";
}

void GcfClient::keepLate(const std::string& m) {
    if (m.compare(0, 5, "RESP ") != 0 || gcfSeq(m, me_).empty()) return;
    if (late_.size() >= 8) late_.erase(late_.begin());
    late_.push_back(m);
}

bool GcfClient::late(const std::string& method, std::string& reply) {
    for (size_t i = 0; i < late_.size(); ++i) {
        if (late_[i].find(" " + method + " ") == std::string::npos) continue;
        reply = late_[i];
        late_.erase(late_.begin() + i);
        return true;
    }
    return false;
}

bool GcfClient::event(std::string& msg, double sec) {
    if (!events_.empty()) {
        msg = events_.front();
        events_.erase(events_.begin());
        return true;
    }
    const double deadline = nowSec() + sec;
    for (double left = sec; left > 0; left = deadline - nowSec()) {
        if (!nextMsg(left, msg)) return false;
        if (msg.compare(0, 5, "EVNT ") == 0) return true;
        keepLate(msg);
    }
    return false;
}

} // namespace nbt
