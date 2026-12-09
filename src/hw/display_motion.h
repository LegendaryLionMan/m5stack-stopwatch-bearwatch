#pragma once

#include <cmath>
#include <cstdint>

namespace watch::hw {
constexpr uint8_t kActiveBrightness = 160;
constexpr uint8_t kStandbyBrightness = 28;

constexpr uint8_t displayBrightness(bool standby, bool uprightOnly, bool orientationKnown, bool upright) {
    if (!standby) return kActiveBrightness;
    return uprightOnly && orientationKnown && !upright ? 0 : kStandbyBrightness;
}

class UprightDetector {
public:
    void sample(uint32_t now, float z, float magnitude) {
        if (!std::isfinite(z) || !std::isfinite(magnitude) || magnitude < .82f || magnitude > 1.18f) {
            pending_ = false;
            return;
        }
        if (now - lastSample_ > 1800) {
            known_ = false;
            pending_ = false;
        }
        lastSample_ = now;
        const bool next = std::abs(z) <= magnitude * (upright_ ? .60f : .42f);
        if (known_ && next == upright_) {
            pending_ = false;
            return;
        }
        if (!pending_ || next != candidate_) {
            pending_ = true;
            candidate_ = next;
            changedAt_ = now;
        } else if (now - changedAt_ >= 360) {
            upright_ = next;
            known_ = true;
            pending_ = false;
        }
    }

    bool known(uint32_t now) const { return known_ && now - lastSample_ <= 1800; }
    bool upright() const { return upright_; }

private:
    uint32_t lastSample_ = 0;
    uint32_t changedAt_ = 0;
    bool known_ = false;
    bool upright_ = false;
    bool pending_ = false;
    bool candidate_ = false;
};

class ShakeDetector {
public:
    bool sample(uint32_t now, float highPassMagnitude) {
        const auto impulse = std::abs(highPassMagnitude);
        if (impulse < .45f) armed_ = true;
        if (!armed_ || impulse <= 1.30f) return false;
        armed_ = false;
        if (triggered_ && now - lastWake_ < 1800) return false;
        const auto gap = now - firstPeak_;
        if (!pending_ || gap > 480) {
            pending_ = true;
            firstPeak_ = now;
        } else if (gap >= 90) {
            pending_ = false;
            triggered_ = true;
            lastWake_ = now;
            return true;
        }
        return false;
    }

private:
    uint32_t firstPeak_ = 0;
    uint32_t lastWake_ = 0;
    bool pending_ = false;
    bool triggered_ = false;
    bool armed_ = true;
};
}  // namespace watch::hw
