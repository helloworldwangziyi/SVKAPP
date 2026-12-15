#include "svk/scroll.h"

#include <algorithm>
#include <cmath>

namespace svk {

float ScrollModel::maxOffset() const {
    return std::max(0.0F, contentExtent_ - viewportExtent_);
}

void ScrollModel::setExtents(float contentExtent, float viewportExtent) {
    contentExtent_ = std::max(0.0F, contentExtent);
    viewportExtent_ = std::max(0.0F, viewportExtent);
    setOffset(offset_);
}

void ScrollModel::setOffset(float offset) {
    offset_ = std::clamp(offset, 0.0F, maxOffset());
}

float ScrollModel::scrollBy(float delta) {
    const float previous = offset_;
    setOffset(previous + delta);
    return offset_ - previous;
}

void FlingModel::start(float velocity, double timeSeconds) {
    if (!std::isfinite(velocity) || !std::isfinite(timeSeconds)) {
        stop();
        return;
    }
    velocity_ = velocity;
    lastTime_ = timeSeconds;
    active_ = true;
}

void FlingModel::stop() {
    active_ = false;
    velocity_ = 0.0F;
}

void FlingModel::advance(double timeSeconds, float decay, float minimumVelocity,
                         const std::function<bool(float)>& scrollBy) {
    if (!active_ || timeSeconds <= lastTime_) return;
    const float dt = std::clamp(static_cast<float>(timeSeconds - lastTime_), 0.0F, 0.05F);
    const float safeDecay = std::max(0.0001F, decay);
    const float factor = std::exp(-safeDecay * dt);
    const bool moved = scrollBy(velocity_ * (1.0F - factor) / safeDecay);
    velocity_ *= factor;
    lastTime_ = timeSeconds;
    if (std::abs(velocity_) < minimumVelocity || !moved) stop();
}

} // namespace svk
