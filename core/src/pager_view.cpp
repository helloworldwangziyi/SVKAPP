#include "svk/pager_view.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace svk {
namespace {

float resolve(Dimension dimension, float minimum, float maximum, float desired) {
    float value = desired;
    if (dimension.mode == SizeMode::Fixed) value = dimension.value;
    if (dimension.mode == SizeMode::MatchParent && std::isfinite(maximum)) value = maximum;
    value = std::max(value, minimum);
    if (std::isfinite(maximum)) value = std::min(value, maximum);
    return std::max(0.0F, value);
}

} // namespace

PagerView::PagerView(ViewId id, int pageCount)
    : ViewGroup(id), pageCount_(std::max(1, pageCount)), pager_(pageCount_) {}

View& PagerView::addPage(std::unique_ptr<View> page) {
    if (page == nullptr) throw std::invalid_argument("Pager page must not be null");
    if (children_.size() >= static_cast<size_t>(pageCount_)) {
        throw std::invalid_argument("Pager page count exceeded");
    }
    return addChild(std::move(page));
}

void PagerView::setOnPageChanged(std::function<void(int)> listener) {
    onPageChanged_ = std::move(listener);
}

void PagerView::animateToPage(int page, double timeSeconds) {
    for (const auto& child : children_) child->cancelMotion();
    pager_.animateTo(page, timeSeconds);
    if (onPageChanged_) onPageChanged_(pager_.selectedPage());
    markDirty(DirtyLayout | DirtyPaint);
}

Size PagerView::measure(const Constraints& constraints) {
    Size desired;
    for (auto& child : children_) {
        if (!child->visible()) continue;
        const Size size = child->measure(Constraints{
            constraints.maxWidth, constraints.maxWidth, 0.0F, INFINITY});
        desired.width = std::max(desired.width, size.width);
        desired.height = std::max(desired.height, size.height);
    }
    measuredSize_ = Size{
        resolve(layoutParams_.width, constraints.minWidth, constraints.maxWidth, desired.width),
        resolve(layoutParams_.height, constraints.minHeight, constraints.maxHeight, desired.height),
    };
    return measuredSize_;
}

void PagerView::layout(const Rect& frame) {
    View::layout(frame);
    for (size_t index = 0; index < children_.size(); ++index) {
        auto& child = children_[index];
        const auto& params = child->layoutParams();
        const float height = params.height.mode == SizeMode::Fixed ? params.height.value
            : (params.height.mode == SizeMode::MatchParent ? frame_.height : child->measuredSize().height);
        const float left = frame_.x + (static_cast<float>(index) - pager_.progress()) * frame_.width;
        child->layout(Rect{left, frame_.y, frame_.width, std::max(0.0F, height)});
    }
}

void PagerView::draw(Canvas& canvas) const {
    if (!visible() || frame_.empty()) return;
    View::draw(canvas);
    canvas.pushClip(frame_);
    for (const auto& child : children_) {
        const Rect& bounds = child->frame();
        if (bounds.right() <= frame_.left() || bounds.left() >= frame_.right() ||
            bounds.bottom() <= frame_.top() || bounds.top() >= frame_.bottom()) continue;
        child->draw(canvas);
    }
    canvas.popClip();
}

void PagerView::drawOverlay(Canvas& canvas) const {
    if (!visible() || frame_.empty()) return;
    canvas.pushClip(frame_);
    for (const auto& child : children_) {
        const Rect& bounds = child->frame();
        if (bounds.right() <= frame_.left() || bounds.left() >= frame_.right()) continue;
        child->drawOverlay(canvas);
    }
    canvas.popClip();
}

void PagerView::advanceFrame(double timeSeconds) {
    if (pager_.advance(timeSeconds)) markDirty(DirtyLayout | DirtyPaint);
    ViewGroup::advanceFrame(timeSeconds);
}

bool PagerView::needsFrame() const {
    return pager_.animating() || ViewGroup::needsFrame();
}

void PagerView::cancelMotion() {
    horizontalDrag_ = false;
    horizontalVelocity_ = 0.0F;
    pager_.finishImmediately();
    markDirty(DirtyLayout | DirtyPaint);
    ViewGroup::cancelMotion();
}

bool PagerView::onInterceptPointerEvent(const PointerEvent& event) {
    if (event.action == PointerAction::Down) downInside_ = frame_.contains(event.position);
    return event.action == PointerAction::Move && downInside_ && event.axis == DragAxis::Horizontal;
}

bool PagerView::onPointerEvent(const PointerEvent& event) {
    switch (event.action) {
        case PointerAction::Down:
            pager_.beginDrag();
            downInside_ = frame_.contains(event.position);
            horizontalDrag_ = false;
            startPosition_ = event.position;
            lastPosition_ = event.position;
            lastEventTime_ = event.timeSeconds;
            horizontalVelocity_ = 0.0F;
            return downInside_;
        case PointerAction::Move: {
            if (event.axis == DragAxis::Pending || event.axis != DragAxis::Horizontal) return true;
            horizontalDrag_ = true;
            const float dx = event.position.x - startPosition_.x;
            const float dt = static_cast<float>(event.timeSeconds - lastEventTime_);
            if (dt > 0.0001F) {
                const float velocity = (event.position.x - lastPosition_.x) / dt;
                horizontalVelocity_ = horizontalVelocity_ * 0.65F + velocity * 0.35F;
            }
            if (frame_.width > 0.0F) {
                pager_.dragTo(pager_.dragOrigin() - dx / frame_.width);
                markDirty(DirtyLayout | DirtyPaint);
            }
            lastPosition_ = event.position;
            lastEventTime_ = event.timeSeconds;
            return true;
        }
        case PointerAction::Up: {
            if (horizontalDrag_) {
                float predicted = pager_.progress();
                if (frame_.width > 0.0F) predicted -= horizontalVelocity_ * 0.12F / frame_.width;
                for (const auto& child : children_) child->cancelMotion();
                pager_.settleFromDrag(predicted, event.timeSeconds);
                if (onPageChanged_) onPageChanged_(pager_.selectedPage());
                markDirty(DirtyLayout | DirtyPaint);
            } else if (pager_.progress() != static_cast<float>(pager_.selectedPage())) {
                animateToPage(pager_.selectedPage(), event.timeSeconds);
            }
            horizontalDrag_ = false;
            return true;
        }
        case PointerAction::Cancel:
            if (horizontalDrag_) {
                pager_.cancelDrag(event.timeSeconds);
                if (onPageChanged_) onPageChanged_(pager_.selectedPage());
                markDirty(DirtyLayout | DirtyPaint);
            } else if (!pager_.animating() && pager_.progress() != static_cast<float>(pager_.selectedPage())) {
                animateToPage(pager_.selectedPage(), event.timeSeconds);
            }
            horizontalDrag_ = false;
            return true;
    }
    return false;
}

} // namespace svk
