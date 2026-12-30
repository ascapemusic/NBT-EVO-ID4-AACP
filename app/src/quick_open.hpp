// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Was the menu entry's page opened with one of iDrive's keys 1 to 8? Then the driver wants the phone, not the page.
// iDrive does not tell: a key does what the row in the menu does. So nbt-aad, which hears the keys and the controller, notes
// the last press in a file, "<key> <ms>" (key 0: the controller was pushed), and the menu entry looks at it when its page opens.
#ifndef NBT_QUICK_OPEN_HPP
#define NBT_QUICK_OPEN_HPP
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

namespace nbt {
// Always the same length, written over the old one: whoever reads never finds it empty or half.
inline void notePress(const char* file, int key, uint32_t ms) {
    char b[24];
    const int n = snprintf(b, sizeof b, "%d %10u\n", key, (unsigned)ms);
    const int fd = open(file, O_WRONLY | O_CREAT, 0644);
    if (fd < 0) return;
    (void)!write(fd, b, (size_t)n);
    close(fd);
}
inline bool lastPress(const char* file, int* key, uint32_t* ms) {
    FILE* f = fopen(file, "r");
    if (!f) return false;
    unsigned t = 0;
    const bool ok = fscanf(f, "%d %u", key, &t) == 2 && *key >= 0;
    fclose(f);
    *ms = t;
    return ok;
}

class QuickOpen {
public:
    enum { kBeforeMs = 2000,    // the press (or its release) was at most so long before the page opened
           kAfterMs = 600 };    // nbt-aad may hear of it a little later than iDrive
    QuickOpen() : at_(0), used_(0), served_(false) {}
    void opened(uint32_t now) { at_ = now | 1u; }
    void left() { at_ = 0; }
    // At the opening and at each poll after it, with the last press. The key's number once, when it opened the page; else 0.
    int by(int key, uint32_t ms, uint32_t now) {
        if (!at_) return 0;
        const int32_t before = (int32_t)(at_ - ms);
        const bool near = before <= (int32_t)kBeforeMs && before >= -(int32_t)kAfterMs;
        if (!near || (key && served_ && (uint32_t)(ms - used_) < (uint32_t)kBeforeMs)) {   // none yet, or the one already served
            if (now - at_ > (uint32_t)kAfterMs && (int32_t)(now - at_) > 0) at_ = 0;
            return 0;
        }
        at_ = 0;
        if (key) { used_ = ms; served_ = true; }
        return key;
    }
private:
    uint32_t at_;      // when the page opened, until it is known by what
    uint32_t used_;    // the last key's press that was served
    bool served_;
};
}  // namespace nbt
#endif
