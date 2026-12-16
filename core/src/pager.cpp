#include "svk/pager.h"

#include "svk/geometry.h"

#include <algorithm>
#include <cmath>

namespace svk {
namespace {

float easeOutCubic(float value) {
    const float inverse = 1.0F - value;
    return 1.0F - inverse * inverse * inverse;
}

} // namespace

PagerModel::PagerModel(int pageCount) : pageCount_(std::max(1, pageCount)) {}

void PagerModel::beginDrag() {
    animating_ = false;
    dragOrigin_ = progress_;
}

void PagerModel::dragTo(float progress) {
    progress_ = clamp(progress, 0.0F, static_cast<float>(pageCount_ - 1));
}

void PagerModel::settleFromDrag(float predictedProgress, double timeSeconds) {
    // 手势落页统一经过相邻页约束；直接调用 animateTo 的按钮导航不受此限制。
    animateTo(adjacentPageForProgress(predictedProgress), timeSeconds);
}

void PagerModel::cancelDrag(double timeSeconds) {
    animateTo(adjacentPageForProgress(progress_), timeSeconds);
}

void PagerModel::animateTo(int page, double timeSeconds) {
    selectedPage_ = std::max(0, std::min(page, pageCount_ - 1));
    animationStart_ = progress_;
    animationStartTime_ = timeSeconds;
    animating_ = animationStart_ != static_cast<float>(selectedPage_);
}

bool PagerModel::advance(double timeSeconds) {
    if (!animating_) return false;
    const float t = clamp(static_cast<float>((timeSeconds - animationStartTime_) / 0.18), 0.0F, 1.0F);
    progress_ = t >= 1.0F ? static_cast<float>(selectedPage_) :
        animationStart_ + (static_cast<float>(selectedPage_) - animationStart_) * easeOutCubic(t);
    if (t >= 1.0F) animating_ = false;
    return true;
}

void PagerModel::finishImmediately() {
    animating_ = false;
    progress_ = static_cast<float>(selectedPage_);
}

int PagerModel::adjacentPageForProgress(float progress) const {
    const int origin = std::clamp(static_cast<int>(std::lround(dragOrigin_)), 0, pageCount_ - 1);
    const int desired = static_cast<int>(std::lround(clamp(
        progress, 0.0F, static_cast<float>(pageCount_ - 1))));
    return std::clamp(desired, std::max(0, origin - 1), std::min(pageCount_ - 1, origin + 1));
}

} // namespace svk
