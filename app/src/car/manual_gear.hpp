// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 CarsDone
#ifndef CAR_MANUAL_GEAR_HPP
#define CAR_MANUAL_GEAR_HPP

// With a manual gearbox the car says only two gears: 2 in R and 0 out of it (issue 60, an F20). For an automatic 0 says
// nothing, and R is followed by N, P or D. So 0 straight after R means "out of reverse" only in a car that has never said
// another gear: an automatic whose signal drops out in R keeps the screen for the camera.

namespace nbt {
namespace car {

class ManualGear {
public:
    ManualGear() : other_(false), reverse_(false) {}
    // N, P or a forward gear: such a car has an automatic.
    static bool automatic(int raw) { return raw == 1 || (raw >= 3 && raw <= 14); }
    // Every gear the car says, in order. True: this 0 is the way out of reverse.
    bool out(int raw) {
        if (automatic(raw)) other_ = true;
        const bool left = raw == 0 && reverse_ && !other_;
        if (raw >= 0 && raw <= 14) reverse_ = raw == 2;
        return left;
    }

private:
    bool other_, reverse_;
};

} // namespace car
} // namespace nbt

#endif
