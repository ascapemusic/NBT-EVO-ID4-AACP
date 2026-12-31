// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Host test of rhmiapp_id4/idrive_key_hold.hpp against a stand-in for iDrive: its thread list, event queues with virtual
// tables and events. Checks: turns, pushes and BACK are held back only while asked to, only from the controller's places and
// each event once disposed of; MENU once for the phone and twice for iDrive; a release goes the way of its press; other software, a list without queues and a second
// entry change nothing; of several known versions the right one is taken; remove() gives the queues their own tables back; the hold ends by itself.
#define NBT_AAD4_HOST_TEST 1
#include "../rhmiapp_id4/idrive_key_hold.hpp"
#include <assert.h>
#include <stdio.h>
#include <algorithm>

static uint32_t g_now = 1000;
namespace keyhold { namespace { uint32_t ms() { return g_now; } } }

struct Event { void** table; uint32_t a, b, c, key; uint8_t pressed, p1[3]; int32_t repeat; };   // ours: pointer first
static int g_queued, g_disposed;
static uintptr_t g_from;
static void* __attribute__((noinline)) realPost(void*, void*) { ++g_queued; g_from = (uintptr_t)__builtin_return_address(0); return (void*)1; }
static void dispose(void*) { ++g_disposed; }
static void* other(void*, void*) { assert(!"wrong function"); return 0; }

static void* g_queueTable[2 + 40];        // in front: offset, type
static void* g_threadTable[4];
static void* g_eventTable[16];
struct ThreadPart { void** table; };
struct QueueObject { void** table; char fill[24 - sizeof(void*)]; ThreadPart thread; };
static QueueObject g_q[3];
static struct { char before[192]; void** array; uint32_t size; } g_threads;
static void* g_list[5];
static ThreadPart g_plainThread;

// Five calls from five places; __builtin_return_address in realPost tells each one's address before the hold is in.
typedef void* (*Call)(void*, void*);
#define SITE(n) static void* __attribute__((noinline)) n(QueueObject* q, Event* e) { \
    void* r = ((Call)q->table[7])(q, e); __asm__ volatile("nop"); return (char*)r + 0; }
SITE(turnSite) SITE(touchSite) SITE(clearSite) SITE(keySite) SITE(upSite) SITE(otherSite)

static const uint8_t kFakeCode[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };

// 1: reached iDrive, 0: held back (and disposed of)
static int send(void* (*site)(QueueObject*, Event*), unsigned key, int pressed) {
    Event e;
    memset(&e, 0, sizeof e);
    e.table = g_eventTable;
    *(uint32_t*)((uint8_t*)&e + 16) = key;
    ((uint8_t*)&e)[20] = (uint8_t)pressed;
    const int q = g_queued, d = g_disposed;
    site(&g_q[0], &e);
    assert(g_queued - q + g_disposed - d == 1);
    return g_queued - q;
}
static uintptr_t where(void* (*site)(QueueObject*, Event*)) { assert(send(site, 8, 0) == 1); return g_from; }

int main() {
    using namespace keyhold;
    for (int i = 0; i < 40; ++i) g_queueTable[2 + i] = (void*)&other;
    g_queueTable[2 + 7] = (void*)&realPost;
    for (int i = 0; i < 16; ++i) g_eventTable[i] = (void*)&other;
    g_eventTable[7] = (void*)&dispose;
    for (int i = 0; i < 3; ++i) { g_q[i].table = g_queueTable + 2; g_q[i].thread.table = g_threadTable; }
    g_plainThread.table = g_threadTable + 1;
    g_list[0] = &g_plainThread; g_list[1] = &g_q[0].thread; g_list[2] = NULL; g_list[3] = &g_q[1].thread; g_list[4] = &g_q[2].thread;
    g_threads.array = g_list; g_threads.size = 5;

    Range code[1] = { { (uintptr_t)kFakeCode, sizeof kFakeCode, 0x3fca88c5 } };
    assert(crc32(kFakeCode, sizeof kFakeCode) == 0x3fca88c5);
    Layout l;
    memset(&l, 0, sizeof l);
    l.code = code; l.codes = 1;
    l.turn = where(turnSite); l.touch = where(touchSite);
    l.keys[0] = where(clearSite); l.keys[1] = where(keySite); l.keys[2] = where(upSite);
    l.threads = (uintptr_t)&g_threads; l.threadPart = 24;
    l.tables[2].queue = (uintptr_t)(g_queueTable + 2); l.tables[2].thread = (uintptr_t)g_threadTable;

    code[0].crc ^= 1;
    assert(!strcmp(install(l), "another iDrive software") && g_q[0].table == g_queueTable + 2 && !g_count);
    code[0].crc ^= 1;
    g_threads.size = 1;
    assert(!strcmp(install(l), "no queue found") && !g_count);
    g_threads.size = 5;
    void** const foreign = g_threadTable + 2;
    g_q[1].table = foreign;                                  // the other entry's hold is in already
    assert(strstr(install(l), "other entry") && !g_count && g_q[0].table == g_queueTable + 2 && g_q[1].table == foreign);
    g_q[1].table = g_queueTable + 2;

    // a list of versions: the one whose code is there, wherever it stands; none of them; and what is wrong with the right one is said
    Range code2[1] = { { (uintptr_t)kFakeCode, sizeof kFakeCode, 1 } }, code3[1] = { { 16, 8, 1 } };
    Layout all[3] = { l, l, l };
    all[0].code = code2; all[1].code = code3; all[2].code = code2;
    all[0].turn = all[0].touch = 1; all[0].name = "one"; all[2].name = "three";
    assert(!strcmp(install(all), "another iDrive software") && !g_count && !g_layout && g_q[0].table == g_queueTable + 2);
    all[2].code = code; g_threads.size = 1;
    assert(!strcmp(install(all), "no queue found") && !g_count);
    g_threads.size = 5;
    assert(!*install(all) && g_count == 3 && g_layout == &all[2]);
    holdUntil(true); assert(!send(turnSite, 13, 0) && !send(touchSite, 60, 0)); remove();
    assert(!g_count && send(turnSite, 13, 0));
    std::swap(all[0], all[2]);                               // the first in the list
    assert(!*install(all) && g_layout == &all[0] && !strcmp(g_layout->name, "three")); remove();

    assert(!*install(l) && g_count == 3);
    for (int i = 0; i < 3; ++i) assert(g_q[i].table != g_queueTable + 2 && g_q[i].table[6] == (void*)&other && g_q[i].table[-1] == NULL);
    assert(!*install(l) && g_count == 3);                    // once is enough

    // nothing on screen: iDrive gets it all
    for (unsigned k = 1; k <= 15; ++k) assert(send(keySite, k, 1) && send(keySite, k, 0));
    assert(send(turnSite, 13, 0) && send(touchSite, 60, 0));

    holdUntil(true);
    assert(!send(turnSite, 13, 0) && !send(turnSite, 14, 0) && !send(touchSite, 60, 0));
    assert(send(otherSite, 13, 0) && send(otherSite, 8, 1));  // the steering wheel, the radio's own buttons
    const unsigned held[] = { 2, 8, 9, 10, 11, 12 }, free_[] = { 1, 3, 4, 5, 6, 7, 15 };
    for (unsigned i = 0; i < 6; ++i) assert(!send(keySite, held[i], 1) && !send(keySite, held[i], 1) && !send(keySite, held[i], 0));
    for (unsigned i = 0; i < 7; ++i) assert(send(keySite, free_[i], 1) && send(keySite, free_[i], 0));
    assert(send(keySite, 50, 1));
    g_toPhone = true;                                         // MEDIA, MAP (TEL) and NAV for the phone; OPTION and COM (RADIO) stay iDrive's
    const unsigned phone[] = { 4, 6, 7 }, radio[] = { 5, 15 };
    for (unsigned i = 0; i < 2; ++i) assert(send(keySite, radio[i], 1) && send(keySite, radio[i], 0));
    for (unsigned i = 0; i < 3; ++i) assert(!send(keySite, phone[i], 1) && !send(keySite, phone[i], 0));
    assert(send(keySite, 3, 1) && send(keySite, 3, 0));
    // MENU: the first press is the phone's, a quick second one iDrive's, from first press to last release
    assert(!send(keySite, 1, 1) && !send(keySite, 1, 1) && !send(keySite, 1, 0));
    g_now += 500; holdUntil(true); assert(send(keySite, 1, 1)); g_now += 1000; holdUntil(true); assert(send(keySite, 1, 1) && send(upSite, 1, 0));
    assert(!send(keySite, 1, 1) && !send(keySite, 1, 0)); g_now += 850; holdUntil(true); assert(!send(keySite, 1, 1) && !send(keySite, 1, 0));   // too slow
    assert(!send(keySite, 2, 1) && !send(keySite, 2, 0) && !send(keySite, 1, 1) && !send(keySite, 1, 0));                   // another key between
    g_now += 5000; holdUntil(false); holdNavUntil(true); assert(!send(keySite, 1, 1) && !send(keySite, 1, 0));             // on iDrive's screens
    g_now += 300; holdNavUntil(false); assert(send(keySite, 1, 1) && send(keySite, 1, 0));                                 // no phone any more
    // "MENU double press" Off: every press is iDrive's, on both screens; MEDIA, TEL and NAV stay the phone's. Changed between press and release too
    g_now += 5000; holdUntil(true); g_menuTwice = false;
    for (int i = 0; i < 3; ++i) { assert(send(keySite, 1, 1) && send(keySite, 1, 0)); g_now += 200; holdUntil(true); }
    for (unsigned i = 0; i < 3; ++i) assert(!send(keySite, phone[i], 1) && !send(keySite, phone[i], 0));
    holdUntil(false); holdNavUntil(true); assert(send(keySite, 1, 1) && send(keySite, 1, 0)); holdNavUntil(false); holdUntil(true);
    g_menuTwice = true; assert(!send(keySite, 1, 1)); g_menuTwice = false; assert(!send(keySite, 1, 0));
    g_menuTwice = true; g_now += 5000;
    holdUntil(true); g_toPhone = false; assert(send(keySite, 1, 1) && send(keySite, 1, 0));

    // NAV alone, on iDrive's own screens; let go under the phone, and ending by itself
    holdUntil(false); holdNavUntil(true);
    for (unsigned k = 1; k <= 15; ++k) if (k != 7) assert(send(keySite, k, 1) && send(keySite, k, 0));
    assert(send(turnSite, 13, 0) && !send(keySite, 7, 1) && !send(keySite, 7, 1) && send(otherSite, 7, 1));
    holdNavUntil(false); holdUntil(true); assert(!send(keySite, 7, 0)); holdUntil(false);
    assert(send(keySite, 7, 1) && send(keySite, 7, 0));
    holdNavUntil(true); g_now += kHoldMs + 10; assert(send(keySite, 7, 1) && send(keySite, 7, 0));
    holdUntil(true);

    // pressed under the phone, let go in iDrive: the release is held back too, the next press is not
    assert(!send(keySite, 8, 1));
    holdUntil(false);
    assert(!send(upSite, 8, 0) && send(keySite, 8, 1));
    // pressed in iDrive, let go under the phone: iDrive gets the release
    holdUntil(true);
    assert(send(clearSite, 8, 0) && !send(keySite, 8, 1) && !send(clearSite, 8, 0));

    // not renewed: it ends by itself, also over the clock's end
    g_now += kHoldMs - 10; assert(!send(turnSite, 13, 0));
    g_now += 20; assert(send(turnSite, 13, 0));
    g_now = 0xffffff00u; holdUntil(true); g_now += 0x200; assert(!send(turnSite, 13, 0));
    g_now += kHoldMs; assert(send(turnSite, 13, 0));

    holdUntil(true);
    remove();
    for (int i = 0; i < 3; ++i) assert(g_q[i].table == g_queueTable + 2);
    assert(!g_count && send(turnSite, 13, 0));
    printf("test_idrive_key_hold OK\n");
    return 0;
}
