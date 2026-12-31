// SPDX-License-Identifier: GPL-3.0-only
// Host test of the song in the instrument cluster: Android Auto's messages (cluster/media_state.hpp) and CarPlay's file ->
// title, artist and bar on a stand-in cluster; off by default, away when paused, for a route, for iDrive's own route. On a
// 6WA with the old fields: name and bar, no distance, the pictures left as after a route, and the route has the area. The stand-in is test_id4_cluster.cpp's.
#define main other_main
#include "test_id4_cluster.cpp"
#undef main
#include "cluster/media_state.hpp"

static void play(int state, int at) { std::string m; vint(m, 1, state); sub(m, 2, "Player"); vint(m, 3, at); nbt::mediafile::message(0x8001, (const uint8_t*)m.data(), m.size()); }
static void track(const char* title, const char* artist, int length) {
    std::string m; sub(m, 1, title); sub(m, 2, artist); if (length) vint(m, 6, length);
    nbt::mediafile::message(0x8003, (const uint8_t*)m.data(), m.size());
}
static size_t widest(const std::vector<nbt::most::Msg>& v, unsigned h) {   // the right end of the last bar's filling
    size_t x = 0;
    for (size_t i = 0; i < v.size(); ++i) if (v[i].fkt == 0x21D && v[i].inst == 0 && (v[i].data[0] << 8 | v[i].data[1]) == (int)h) x = v[i].data[10] << 8 | v[i].data[11];
    return x;
}
static int lastOn(const std::vector<nbt::most::Msg>& v, unsigned h) {   // a field's last visibility, -1 = not sent
    int on = -1;
    for (size_t i = 0; i < v.size(); ++i) if (v[i].fkt == 0x204 && v[i].inst == 0 && (v[i].data[0] << 8 | v[i].data[1]) == (int)h) on = v[i].data[2];
    return on;
}
int main() {
    char t[] = "/tmp/clustersongXXXXXX";
    assert(mkdtemp(t)); g_dir = t;
    setenv("NBT_CLUSTER_DIR", t, 1); setenv("NBT_CLUSTER_RAM", t, 1);
    setenv("NBT_NAV_STATE", (g_dir + "/nbt-aad-nav.state").c_str(), 1);
    setenv("NBT_MEDIA_STATE", (g_dir + "/nbt-aad-media.state").c_str(), 1);
    char s[80]; snprintf(s, sizeof s, "connected %d 1 0 0 0 aa\n", (int)getpid()); put("nbt-aad-state", s);
    // the file
    track("A very long title\nwith a line", "Artist", 200); play(2, 30);
    NowPlaying np;
    assert(readNowPlaying(np) && np.state == 2 && np.position == 30 && np.duration == 200 && np.song == "A very long title with a line" && np.artist == "Artist");
    track("Song", "Artist", 200);
    assert(readNowPlaying(np) && np.song == "Song" && np.duration == 200);
    { std::string l; for (int i = 0; i < 150; ++i) l += "\xc3\xa9"; std::string m = "\x0a"; m += (char)(300 & 0x7f | 0x80); m += (char)(300 >> 7); m += l;
      nbt::mediafile::message(0x8003, (const uint8_t*)m.data(), m.size()); assert(readNowPlaying(np) && np.song.size() == 200 && np.song == l.substr(0, 200)); }
    track("Song", "Artist", 200); play(2, 100);
    // off by default
    g_car = 2; put("cluster.type", "6wb\n");
    pthread_t th; pthread_create(&th, NULL, run, NULL);
    sleep(4); std::vector<nbt::most::Msg> v = taken();
    assert(lastText(v, 0x1A) != "Song" && !count(v, 0x21D, 0x19) && !count(v, 0x204, 0x17));
    // on: the title, half of the bar; the artist from second 5 on; the title again
    put("song-info.on", "on\n"); sleep(3); v = taken();
    assert(lastText(v, 0x1A) == "Song" && count(v, 0x204, 0x17));
    const size_t half = widest(v, kLanes);
    assert(half > 130 && half < 155);
    sleep(4); assert(lastText(taken(), 0x1A) == "Artist");
    sleep(5); assert(lastText(taken(), 0x1A) == "Song");   // 12 s: the song came on up to 1.25 s after the file, the title is back 10 s after that
    play(2, 190); sleep(2); assert(widest(taken(), kLanes) > 250);
    // paused: gone after 3 s, back with the next song (no length: no bar)
    play(3, 190); sleep(5); v = taken(); assert(lastText(v, 0x1A) == "");
    track("Radio", "", 0); play(2, 1); sleep(2); v = taken();
    assert(lastText(v, 0x1A) == "Radio" && !count(v, 0x21D, kLanes));
    // a route: the guidance has the area, the song is back after it
    status(1); step(8, "Main St"); dist(400); sleep(2); assert(lastText(taken(), 0x1A) == "Main St");
    sleep(2); assert(lastText(taken(), 0x1A) != "Radio");
    status(2); sleep(2); assert(lastText(taken(), 0x1A) == "Radio");
    // iDrive's own route: nothing of ours, also no clearing
    for (int i = 0; i < 6; ++i) { std::vector<uint8_t> d; d.push_back(0); d.push_back(0x25); answer(0, 0xC06, 0xD, d); }
    sleep(1); taken(); track("Next", "", 0); sleep(2); assert(taken().empty());
    g_bmwUntil = 0; sleep(2); assert(lastText(taken(), 0x1A) == "Next");
    // CarPlay's song comes from its own file
    snprintf(s, sizeof s, "connected %d 1 0 0 0 carplay\n", (int)getpid()); put("nbt-aad-state", s);
    put("nbt-carplay-media.state", "seq=1\ntrack=1\nstate=2\nposition=5\nduration=100\nsource=x\ntitle=On the iPhone\nartist=\nalbum=\ncover=0\n");
    sleep(2); assert(lastText(taken(), 0x1A) == "On the iPhone");
    // the row off: gone; the phone away: gone
    unlink((g_dir + "/song-info.on").c_str()); sleep(2); assert(lastText(taken(), 0x1A) == "");
    put("song-info.on", "on\n"); sleep(2); assert(lastText(taken(), 0x1A) == "On the iPhone");
    // iDrive's own route starts: 3 s for iDrive to draw over it, then the song goes; it is back when the route is over
    {
        char r[40]; snprintf(r, sizeof r, "route 1 %-10d\n", (int)getpid());
        taken(); put("nbt-aad-bmwroute", r); sleep(2); assert(lastText(taken(), 0x1A) == "?"); sleep(3); assert(lastText(taken(), 0x1A) == "");
        sleep(2); assert(taken().empty());
        r[6] = '0'; put("nbt-aad-bmwroute", r); sleep(2); assert(lastText(taken(), 0x1A) == "On the iPhone");
        unlink((g_dir + "/nbt-aad-bmwroute").c_str());
    }
    put("nbt-aad-state", "idle 1 0 0 0 0\n"); sleep(5); assert(lastText(taken(), 0x1A) == "");
    put("nbt-aad-state", s);
    // a 6WA with the old fields: the frame, the name and the bar, without distance and unit
    g_car = 1; put("cluster.type", "6wa\n"); sleep(5); v = taken();
    assert(lastText(v, 2) == "On the iPhone" && lastOn(v, 1) == 1 && lastOn(v, 2) == 1 && lastOn(v, 3) == 0 && lastOn(v, 4) == 0);
    assert(count(v, 0x21D, 5) + count(v, 0x21D, 6) > 0);
    for (size_t i = 0; i < v.size(); ++i) if (v[i].fkt == 0x21D && v[i].data[1] <= 6) for (size_t k = 6; k + 3 < v[i].data.size(); k += 4)   // inside the 126 x 77 picture
        assert((v[i].data[k] << 8 | v[i].data[k + 1]) <= 126 && (v[i].data[k + 2] << 8 | v[i].data[k + 3]) <= 77);
    // a route takes the area, with its distance; the song is back after it
    status(1); step(8, "Main St"); dist(400); sleep(2); v = taken();
    assert(lastText(v, 2) == "Main St" && lastOn(v, 3) == 1 && lastOn(v, 4) == 1);
    status(2); sleep(3); v = taken();
    assert(lastText(v, 2) == "On the iPhone" && lastOn(v, 1) == 1 && lastOn(v, 3) == 0);
    // off: the frame away, the pictures as iDrive leaves them (6 on, 5 off), the street field on and empty
    unlink((g_dir + "/song-info.on").c_str()); sleep(3); v = taken();
    assert(lastText(v, 2) == "" && lastOn(v, 1) == 0 && lastOn(v, 5) == 0 && lastOn(v, 6) == 1 && lastOn(v, 2) != 0);
    sleep(2); assert(taken().empty());
    nbt::mediafile::ended(); assert(access((g_dir + "/nbt-aad-media.state").c_str(), F_OK));
    if (system(("rm -rf " + g_dir).c_str())) {}
    printf("[PASS] test_cluster_song\n");
    fflush(stdout);
    _exit(0);
}
