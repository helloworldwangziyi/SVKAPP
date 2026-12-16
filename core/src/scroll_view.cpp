#include "svk/scroll_view.h"

#include <algorithm>
#include <cmath>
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

ScrollView::ScrollView(ViewId id, float density, std::unique_ptr<View> content)
    : ViewGroup(id), density_(density) {
    if (content != nullptr) setContent(std::move(content));
}

void ScrollView::setContent(std::unique_ptr<View> content) {
    if (content == nullptr) return;
    children_.clear();
    addChild(std::move(content));
}

void ScrollView::setContentScrollMode(ScrollContentMode mode) {
    if (contentMode_ == mode) return;
    contentMode_ = mode;
    appliedOffset_.reset();
    markDirty(DirtyLayout | DirtyPaint);
}

void ScrollView::setScrollConsumer(ScrollConsumer consumer) {
    consumer_ = std::move(consumer);
}

void ScrollView::setOnOffsetChanged(std::function<void(float)> listener) {
    onOffsetChanged_ = std::move(listener);
    if (onOffsetChanged_) onOffsetChanged_(scroll_.offset());
}

void ScrollView::setContentExtent(float extent) {
    const float updated = std::max(0.0F, extent);
    if (explicitContentExtent_ == updated) return;
    explicitContentExtent_ = updated;
    updateExtents();
    markDirty(DirtyLayout | DirtyPaint);
}

void ScrollView::useMeasuredContentExtent() {
    if (!explicitContentExtent_) return;
    explicitContentExtent_.reset();
    updateExtents();
    markDirty(DirtyLayout | DirtyPaint);
}

void ScrollView::setScrollbarVisible(bool visible) {
    if (scrollbarVisible_ == visible) return;
    scrollbarVisible_ = visible;
    invalidate();
}

void ScrollView::setFlingConfig(float decay, float maximumVelocity) {
    flingDecay_ = std::max(0.0001F, decay);
    maximumFlingVelocity_ = maximumVelocity;
}

Size ScrollView::measure(const Constraints& constraints) {
    Size desired;
    measuredContentExtent_ = 0.0F;
    if (!children_.empty()) {
        auto& content = children_.front();
        const auto& params = content->layoutParams();
        const float maxWidth = std::max(0.0F, constraints.maxWidth - params.margin.horizontal());
        const Size size = content->measure(Constraints{0.0F, maxWidth, 0.0F, INFINITY});
        desired.width = size.width + params.margin.horizontal();
        measuredContentExtent_ = size.height + params.margin.vertical();
        desired.height = measuredContentExtent_;
    }
    measuredSize_ = Size{
        resolve(layoutParams_.width, constraints.minWidth, constraints.maxWidth, desired.width),
        resolve(layoutParams_.height, constraints.minHeight, constraints.maxHeight, desired.height),
    };
    return measuredSize_;
}

void ScrollView::layout(const Rect& frame) {
    View::layout(frame);
    updateExtents();
    if (children_.empty()) return;
    auto& content = children_.front();
    const auto& params = content->layoutParams();
    const float width = params.width.mode == SizeMode::MatchParent
        ? std::max(0.0F, frame_.width - params.margin.horizontal())
        : std::min(content->measuredSize().width, std::max(0.0F, frame_.width - params.margin.horizontal()));
    const float height = contentMode_ == ScrollContentMode::ViewportOffset
        ? frame_.height
        : std::max(frame_.height, measuredContentExtent_ - params.margin.vertical());
    const float y = contentMode_ == ScrollContentMode::Translated ? frame_.y - scroll_.offset() : frame_.y;
    content->layout(Rect{frame_.x + params.margin.left, y + params.margin.top, width, height});
}

void ScrollView::setOffset(float offset) {
    resumeOffset_ = 0.0F;
    scroll_.setOffset(offset);
    applyOffset();
}

bool ScrollView::scrollBy(float delta) {
    resumeOffset_ = 0.0F;
    if (consumer_) return consumer_(*this, delta);
    return scrollContentBy(delta) != 0.0F;
}

float ScrollView::scrollContentBy(float delta) {
    const float consumed = scroll_.scrollBy(delta);
    applyOffset();
    return consumed;
}

void ScrollView::updateExtents() {
    const float extent = explicitContentExtent_.value_or(measuredContentExtent_);
    scroll_.setExtents(extent, frame_.height);
    if (resumeOffset_ > 0.0F) scroll_.setOffset(resumeOffset_);
    applyOffset();
}

void ScrollView::applyOffset() {
    if (appliedOffset_ == scroll_.offset()) return;
    appliedOffset_ = scroll_.offset();
    if (contentMode_ == ScrollContentMode::ViewportOffset && onOffsetChanged_) {
        onOffsetChanged_(scroll_.offset());
        return;
    }
    markDirty(DirtyLayout | DirtyPaint);
}

void ScrollView::advanceFrame(double timeSeconds) {
    fling_.advance(timeSeconds, flingDecay_, 20.0F * density_,
                   [this](float delta) { return scrollBy(delta); });
    ViewGroup::advanceFrame(timeSeconds);
}

bool ScrollView::needsFrame() const {
    return fling_.active() || ViewGroup::needsFrame();
}

void ScrollView::cancelMotion() {
    resumeOffset_ = std::max(resumeOffset_, scroll_.offset());
    fling_.stop();
    dragging_ = false;
    verticalDrag_ = false;
    verticalVelocity_ = 0.0F;
    ViewGroup::cancelMotion();
}

bool ScrollView::onInterceptPointerEvent(const PointerEvent& event) {
    if (event.action == PointerAction::Down) downInside_ = frame_.contains(event.position);
    return event.action == PointerAction::Move && downInside_ && event.axis == DragAxis::Vertical;
}

bool ScrollView::onPointerEvent(const PointerEvent& event) {
    switch (event.action) {
        case PointerAction::Down:
            fling_.stop();
            dragging_ = true;
            verticalDrag_ = false;
            lastPosition_ = event.position;
            lastEventTime_ = event.timeSeconds;
            verticalVelocity_ = 0.0F;
            return true;
        case PointerAction::Move: {
            if (!dragging_ || event.axis == DragAxis::Pending) return true;
            if (event.axis == DragAxis::Horizontal) return true;
            verticalDrag_ = true;
            const float delta = lastPosition_.y - event.position.y;
            const float dt = static_cast<float>(event.timeSeconds - lastEventTime_);
            if (dt > 0.0001F) {
                const float velocity = delta / dt;
                const float weight = std::exp(-dt / 0.04F);
                if (velocity * verticalVelocity_ < 0.0F) verticalVelocity_ = 0.0F;
                verticalVelocity_ = verticalVelocity_ * weight + velocity * (1.0F - weight);
            }
            scrollBy(delta);
            lastPosition_ = event.position;
            lastEventTime_ = event.timeSeconds;
            return true;
        }
        case PointerAction::Up: {
            const bool startFling = dragging_ && verticalDrag_ && event.timeSeconds - lastEventTime_ <= 0.10 &&
                std::abs(verticalVelocity_) > 120.0F * density_;
            dragging_ = false;
            verticalDrag_ = false;
            if (startFling) {
                float velocity = verticalVelocity_;
                if (maximumFlingVelocity_ > 0.0F) {
                    velocity = clamp(velocity, -maximumFlingVelocity_, maximumFlingVelocity_);
                }
                fling_.start(velocity, event.timeSeconds);
                markDirty(DirtyLayout | DirtyPaint);
            }
            return true;
        }
        case PointerAction::Cancel:
            dragging_ = false;
            verticalDrag_ = false;
            verticalVelocity_ = 0.0F;
            return true;
    }
    return false;
}

void ScrollView::drawOverlay(Canvas& canvas) const {
    ViewGroup::drawOverlay(canvas);
    if (scrollbarVisible_) drawScrollbar(canvas);
}

void ScrollView::drawScrollbar(Canvas& canvas) const {
    const float range = scroll_.maxOffset();
    const float inset = 4.0F * density_;
    const float trackHeight = frame_.height - 2.0F * inset;
    if (!visible() || frame_.empty() || range <= 0.0F || trackHeight <= 0.0F) return;
    const float thumbHeight = std::min(trackHeight, std::max(18.0F * density_,
        trackHeight * frame_.height / scroll_.contentExtent()));
    const float y = frame_.top() + inset + (trackHeight - thumbHeight) * scroll_.offset() / range;
    canvas.pushClip(frame_);
    canvas.drawRect(Rect{frame_.right() - inset - 3.0F * density_, y, 3.0F * density_, thumbHeight},
                    Color::rgba(83, 70, 58, 125), 1.5F * density_);
    canvas.popClip();
}

ListView::ListView(ViewId id, ViewId contentId, float density) : ScrollView(id, density) {
    auto items = std::make_unique<Column>(contentId);
    items_ = items.get();
    setContent(std::move(items));
}

View& ListView::addItem(std::unique_ptr<View> item) {
    return items_->addChild(std::move(item));
}

View& ListView::insertItem(size_t index, std::unique_ptr<View> item) {
    return items_->insertChild(index, std::move(item));
}

std::unique_ptr<View> ListView::removeItem(ViewId id) {
    return items_->removeChild(id);
}

bool ListView::moveItem(ViewId id, size_t index) {
    return items_->moveChild(id, index);
}

void ListView::setPadding(Insets padding) {
    items_->setPadding(padding);
}

void ListView::setSpacing(float spacing) {
    items_->setSpacing(spacing);
}

} // namespace svk
