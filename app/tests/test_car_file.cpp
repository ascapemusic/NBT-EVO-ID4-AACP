// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// The file with what the car says about itself, for CarPlay (car/car_file.hpp). The place in here is made up.
#include "car/car_file.hpp"
#include <assert.h>
#include <stdlib.h>
#include <string>
#include <sys/stat.h>
using namespace nbt;

static std::string text(const char* path) {
    char b[1000];
    const int fd = open(path, O_RDONLY);
    if (fd < 0) return "-";
    const ssize_t n = read(fd, b, sizeof(b));
    close(fd);
    assert(n == car::CarFile::kSize);       // always whole
    std::string s(b, (size_t)n);
    return s.substr(0, s.find_last_not_of('\n') + 1);
}

int main() {
    char path[] = "/tmp/car_file_XXXXXX";
    close(mkstemp(path));
    unlink(path);
    car::CarFile f;
    assert(!f.service(path) && text(path) == "-");      // the car said nothing: no file
    CarSpeedSample s = { -900, 4000000000u };
    f.speed(s);
    assert(f.service(path) && text(path) == "speed -900 4000000000");
    struct stat st;
    assert(!stat(path, &st) && (st.st_mode & 077) == 0); // a position is nobody else's business
    assert(!f.service(path));                           // nothing new
    LocationFix x = LocationFix();
    x.lat_e7 = -100000000;
    x.lon_e7 = 1800000000;
    x.accuracy_e3 = 2500;
    x.rx_ms = 7;
    f.fix(x);
    f.gear(102);
    assert(f.service(path) && text(path) == "speed -900 4000000000\ngear 102\nfix -100000000 1800000000 2500 7 -1 -1");
    x.has_speed = x.has_bearing = true;
    x.speed_e3 = 13900;
    x.bearing_e6 = 90000000;
    f.fix(x);
    s.speed_e3 = 0;
    f.speed(s);
    assert(f.service(path) && text(path) == "speed 0 4000000000\ngear 102\nfix -100000000 1800000000 2500 7 13900 90000000");
    f.remove(path);
    assert(text(path) == "-");
    printf("test_car_file OK\n");
    return 0;
}
