// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// What the car says about itself, for CarPlay: nbt-carplay (carplay/cp_loc_feed.c) reads it from a file in RAM and gives it
// to the iPhone. A position: never in a log, and the file goes when nbt-aad ends.
//   speed <mm/s, below 0 in reverse> <ms>       gear <Android Auto's: 0 N, 100 D, 101 P, 102 R>
//   fix <latE7> <lonE7> <accuracy, mm> <ms> <mm/s or -1> <course E6 or -1>
// ms: CLOCK_MONOTONIC, 32 bits. /dev/shmem has no rename, so the file is written over in one go and filled up with line ends
// to a fixed size: a reader never sees half of it.
#ifndef CAR_CAR_FILE_HPP
#define CAR_CAR_FILE_HPP

#include "aa_sensor_msg.hpp"

#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#ifndef NBT_CAR_FILE
#define NBT_CAR_FILE "/dev/shmem/nbt-aad-car"
#endif

namespace nbt {
namespace car {

class CarFile {
public:
    enum { kSize = 256 };
    CarFile() : speed_(), fix_(), haveSpeed_(false), haveFix_(false), gear_(-1), changed_(false) {
        pthread_mutex_init(&m_, NULL);
    }
    ~CarFile() { pthread_mutex_destroy(&m_); }

    // DSI callback thread.
    void speed(const CarSpeedSample& s) { Lock l(&m_); speed_ = s; haveSpeed_ = changed_ = true; }
    void fix(const LocationFix& f) { Lock l(&m_); fix_ = f; haveFix_ = changed_ = true; }
    void gear(int aaGear) { Lock l(&m_); gear_ = aaGear; changed_ = true; }

    // Main loop: writes what is new. False: nothing to write, or it could not be written.
    bool service(const char* path = NBT_CAR_FILE) {
        char b[kSize + 1];
        int n = 0;
        {
            Lock l(&m_);
            if (!changed_) return false;
            changed_ = false;
            if (haveSpeed_) n += snprintf(b + n, sizeof(b) - n, "speed %d %u\n", (int)speed_.speed_e3, (unsigned)speed_.rx_ms);
            if (gear_ >= 0) n += snprintf(b + n, sizeof(b) - n, "gear %d\n", gear_);
            if (haveFix_)
                n += snprintf(b + n, sizeof(b) - n, "fix %d %d %u %u %d %d\n", (int)fix_.lat_e7, (int)fix_.lon_e7,
                              (unsigned)fix_.accuracy_e3, (unsigned)fix_.rx_ms, fix_.has_speed ? (int)fix_.speed_e3 : -1,
                              fix_.has_bearing ? (int)fix_.bearing_e6 : -1);
        }
        memset(b + n, '\n', kSize - n);
        const int fd = open(path, O_WRONLY | O_CREAT, 0600);
        if (fd < 0) return false;
        const bool ok = write(fd, b, kSize) == kSize;
        close(fd);
        return ok;
    }
    void remove(const char* path = NBT_CAR_FILE) { unlink(path); }

private:
    struct Lock {
        pthread_mutex_t* m;
        explicit Lock(pthread_mutex_t* p) : m(p) { pthread_mutex_lock(m); }
        ~Lock() { pthread_mutex_unlock(m); }
    };
    pthread_mutex_t m_;
    CarSpeedSample speed_;
    LocationFix fix_;
    bool haveSpeed_, haveFix_;
    int gear_;
    bool changed_;
    CarFile(const CarFile&);
    CarFile& operator=(const CarFile&);
};

} // namespace car
} // namespace nbt

#endif
