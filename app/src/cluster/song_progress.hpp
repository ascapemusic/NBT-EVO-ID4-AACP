// SPDX-License-Identifier: GPL-3.0-only
// The song in the cluster / head-up display: while a song plays and no navigation uses the guidance area,
// its name stays for the whole song (the artist takes its place from second 5 to 10) and a bar from left to right shows how
// much of it has played. The cluster's own distance bar (227) only goes from bottom to top, so ours is made of polygons.
// The menu's "Song in cluster" row switches both; a file song-bar.off next to the menu app: no bar.
// Included by id4_cluster.cpp, which has the drawing: songOpen, songText, songBar, songClose.
#pragma once
namespace songbar {

// The phone's position in ms, counted on between its messages: Android Auto sends it about once a second, an iPhone perhaps
// only at a change. A position that did not change is not taken as news (media.state is also written for other reasons).
struct Clock {
    std::string title;
    long long phone, base, at;      // the phone's last word (s); ms played at the time "at"
    bool known, playing;
    Clock() : phone(-1), base(0), at(0), known(false), playing(false) {}
    long long played(long long now) const { return playing ? base + (now - at) : base; }
    // age: how old the phone's word is, in ms (only for the first one, when this program starts during a song)
    void update(const std::string& song, bool plays, long long positionS, long long age, long long now) {
        if (!known) { base = (positionS > 0 ? positionS * 1000 : 0) + (plays && age > 0 ? age : 0); at = now; known = true; }
        else if (positionS != phone) {
            // whole seconds: within one of what was counted is the same place, the bar does not jump back
            const long long was = played(now), is = positionS > 0 ? positionS * 1000 : 0;
            base = song == title && was >= is && was < is + 1000 ? was : is;
            at = now;
        } else if (song != title) { base = 0; at = now; }               // the next song, its position not said yet
        else if (plays != playing) { base = played(now); at = now; }
        title = song; phone = positionS; playing = plays;
    }
};

enum { kSteps = 72 };           // as many as the bar has points on the smallest display
// 0..kSteps, -1: no length known (radio, a live stream): no bar
inline int value(long long playedMs, long long lengthS) {
    if (lengthS <= 0) return -1;
    if (playedMs <= 0) return 0;
    return playedMs >= lengthS * 1000 ? kSteps : (int)(playedMs * kSteps / (lengthS * 1000));
}

enum { kRefreshMs = 10000, kStopMs = 3000, kArtistFrom = 5000, kArtistTo = 10000 };

struct Show {
    bool on;
    std::string key, line;          // the song; the text that shows now
    long long since, refresh, gone;
    int drawn;                      // the bar, -1 none
    Show() : on(false), since(0), refresh(0), gone(0), drawn(-1) {}
    // the area is somebody else's now (our guidance, iDrive's navigation, another layout): nothing is sent
    void forget() { on = false; key.clear(); line.clear(); gone = 0; drawn = -1; }
    void hide() { if (on) songClose(); forget(); }
    // title, artist: text fields as they are sent, artist may be empty; v from value()
    void step(bool plays, const std::string& title, const std::string& artist, int v, long long now) {
        if (!plays) {                                   // between two songs it stays; paused: gone after 3 s
            if (on && !gone) gone = now;
            if (on && now - gone >= kStopMs) hide();
            return;
        }
        gone = 0;
        const std::string k = title + '\x01' + artist;
        if (!on || k != key) { key = k; since = now; }
        bool again = false;
        if (!on || now >= refresh) {                    // a Check Control message empties the display: all of it every 10 s
            songOpen(!on);
            again = true; on = true; refresh = now + kRefreshMs;
        }
        const std::string& want = !artist.empty() && now - since >= kArtistFrom && now - since < kArtistTo ? artist : title;
        if (again || want != line) { songText(want); line = want; }
        if (v != drawn || (again && v >= 0)) { songBar(v); drawn = v; }
    }
};

}  // namespace songbar
