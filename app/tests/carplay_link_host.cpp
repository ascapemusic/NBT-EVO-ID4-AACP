// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test helper (tests/test_carplay_wireless.py): nbt-aad's end of the CarPlay link with the real carplay_link.cpp.
// Prints what main.cpp would be told; stdin: "key CODE 0|1", "turn N", "focus", "shown 0|1", "busy 0|1" (Android Auto runs),
// "answer N" (carplay_sound.hpp), "level N MIN" (the car's volume), "giveway". A second argument: the car has a way for CarPlay's sound.
#include "carplay_link.hpp"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static bool g_busy;
static void hex(const char* what, const uint8_t* d, size_t n) {
    printf("%s ", what);
    for (size_t i = 0; i < n; ++i) printf("%02x", d[i]);
    printf("\n");
}
static bool up(void*) { printf("up %d\n", !g_busy); return !g_busy; }
static void down(void*) { printf("down\n"); }
static void config(const uint8_t* d, size_t n, void*) { hex("config", d, n); }
static void picture(std::vector<uint8_t>& d, size_t n, void*) { hex("picture", &d[0], n); d.clear(); }
static void leave(void*) { printf("leave\n"); }
static void sound(bool on, void*) { printf("sound %d\n", on); }
int main(int argc, char** argv) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    nbt::CarplayLink l;
    const nbt::CarplayLink::Callbacks cb = { &up, &down, &config, &picture, &leave, NULL };
    if (argc > 2) l.setSound(&sound, NULL);
    if (!l.start((uint16_t)atoi(argv[1]), cb)) return 1;
    char b[100];
    int a = 0, c = 0;
    while (fgets(b, sizeof(b), stdin)) {
        if (sscanf(b, "key %d %d", &a, &c) == 2) l.key(a, c != 0);
        else if (sscanf(b, "turn %d", &a) == 1) l.turn(65536, a);
        else if (!strncmp(b, "focus", 5)) l.focus(true);
        else if (sscanf(b, "shown %d", &a) == 1) l.shown(a != 0);
        else if (sscanf(b, "busy %d", &a) == 1) g_busy = a != 0;
        else if (sscanf(b, "answer %d", &a) == 1) l.soundAnswer(a);
        else if (sscanf(b, "level %d %d", &a, &c) == 2) l.level(a, c);
        else if (!strncmp(b, "giveway", 7)) l.giveWay();
        l.service();
    }
    return 0;
}
