#include "svk/view.h"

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

View::View(ViewId id) : id_(id) {}

void View::setBackground(Color color) {
    if (background_.value == color.value) return;
    background_ = color;
    invalidate();
}

void View::setCornerRadius(float radius) {
    if (cornerRadius_ == radius) return;
    cornerRadius_ = radius;
    invalidate();
}

void View::setVisible(bool visible) {
    if (visible_ == visible) return;
    visible_ = visible;
    markDirty(DirtyLayout | DirtyPaint);
}

void View::setInteractive(bool interactive) {
    if (interactive_ == interactive) return;
    interactive_ = interactive;
    invalidate();
}

void View::setInvalidationListener(std::function<void()> listener) {
    invalidationListener_ = std::move(listener);
}

void View::setStructureListener(std::function<void()> listener) {
    structureListener_ = std::move(listener);
}

void View::setTextMeasurer(TextMeasurer measurer) {
    if (!textMeasurer_ && !measurer) return;
    textMeasurer_ = std::move(measurer);
    markDirty(DirtyLayout | DirtyPaint);
}

void View::requestLayout() {
    markDirty(DirtyLayout);
}

void View::invalidate() {
    markDirty(DirtyPaint);
}

void View::markDirty(uint8_t flags) {
    const uint8_t updated = static_cast<uint8_t>(dirtyFlags_ | flags);
    // 已包含相同 dirty 时停止上传，同帧多次修改只触发必要的帧请求。
    if (updated == dirtyFlags_) return;
    dirtyFlags_ = updated;
    if (parent_ != nullptr) {
        parent_->markDirty(flags);
    } else if (invalidationListener_) {
        invalidationListener_();
    }
}

void View::notifyStructureChanged() {
    if (parent_ != nullptr) {
        parent_->notifyStructureChanged();
    } else if (structureListener_) {
        structureListener_();
    }
}

Size View::measure(const Constraints& constraints) {
    measuredSize_ = Size{
        resolve(layoutParams_.width, constraints.minWidth, constraints.maxWidth, 0.0F),
        resolve(layoutParams_.height, constraints.minHeight, constraints.maxHeight, 0.0F),
    };
    return measuredSize_;
}

void View::layout(const Rect& frame) {
    frame_ = frame;
}

void View::draw(Canvas& canvas) const {
    if (!visible_ || frame_.empty()) return;
    if ((backgroundForDraw().value & 0xFF000000U) != 0U) {
        canvas.drawRect(frame_, backgroundForDraw(), cornerRadius_);
    }
    onDraw(canvas);
}

void ViewGroup::drawOverlay(Canvas& canvas) const {
    if (!visible_ || frame_.empty()) return;
    canvas.pushClip(frame_);
    for (const auto& child : children_) child->drawOverlay(canvas);
    canvas.popClip();
}

void ViewGroup::advanceFrame(double timeSeconds) {
    View::advanceFrame(timeSeconds);
    for (const auto& child : children_) child->advanceFrame(timeSeconds);
}

bool ViewGroup::needsFrame() const {
    if (View::needsFrame()) return true;
    for (const auto& child : children_) {
        if (child->needsFrame()) return true;
    }
    return false;
}

void ViewGroup::cancelMotion() {
    View::cancelMotion();
    for (const auto& child : children_) child->cancelMotion();
}

View* View::hitTest(Point point) {
    if (!visible_ || !interactive_ || !frame_.contains(point)) return nullptr;
    return acceptsInput() ? this : nullptr;
}

View* View::findView(ViewId id) {
    return id_ == id ? this : nullptr;
}

void View::clearDirty() {
    dirtyFlags_ = DirtyNone;
}

View& ViewGroup::addChild(std::unique_ptr<View> child) {
    return insertChild(children_.size(), std::move(child));
}

View& ViewGroup::insertChild(size_t index, std::unique_ptr<View> child) {
    if (child == nullptr) throw std::invalid_argument("View child must not be null");
    if (index > children_.size()) throw std::out_of_range("View child index out of range");
    notifyStructureChanged();
    child->parent_ = this;
    if (textMeasurer_) child->setTextMeasurer(textMeasurer_);
    auto& result = *child;
    children_.insert(children_.begin() + index, std::move(child));
    markDirty(DirtyLayout | DirtyPaint);
    return result;
}

std::unique_ptr<View> ViewGroup::removeChild(ViewId id) {
    const auto it = std::find_if(children_.begin(), children_.end(),
                                 [id](const auto& child) { return child->id() == id; });
    if (it == children_.end()) return nullptr;
    notifyStructureChanged();
    auto result = std::move(*it);
    children_.erase(it);
    result->parent_ = nullptr;
    markDirty(DirtyLayout | DirtyPaint);
    return result;
}

bool ViewGroup::moveChild(ViewId id, size_t index) {
    if (index >= children_.size()) throw std::out_of_range("View child index out of range");
    const auto it = std::find_if(children_.begin(), children_.end(),
                                 [id](const auto& child) { return child->id() == id; });
    if (it == children_.end()) return false;
    if (static_cast<size_t>(it - children_.begin()) == index) return true;
    notifyStructureChanged();
    auto child = std::move(*it);
    children_.erase(it);
    children_.insert(children_.begin() + index, std::move(child));
    markDirty(DirtyLayout | DirtyPaint);
    return true;
}

void ViewGroup::setTextMeasurer(TextMeasurer measurer) {
    View::setTextMeasurer(measurer);
    for (auto& child : children_) child->setTextMeasurer(measurer);
}

Size ViewGroup::measure(const Constraints& constraints) {
    Size desired;
    for (auto& child : children_) {
        if (!child->visible()) continue;
        const Size size = child->measure(constraints);
        desired.width = std::max(desired.width, size.width);
        desired.height = std::max(desired.height, size.height);
    }
    measuredSize_ = Size{
        resolve(layoutParams_.width, constraints.minWidth, constraints.maxWidth, desired.width),
        resolve(layoutParams_.height, constraints.minHeight, constraints.maxHeight, desired.height),
    };
    return measuredSize_;
}

void ViewGroup::draw(Canvas& canvas) const {
    if (!visible_ || frame_.empty()) return;
    View::draw(canvas);
    canvas.pushClip(frame_);
    for (const auto& child : children_) child->draw(canvas);
    canvas.popClip();
}

View* ViewGroup::hitTest(Point point) {
    if (!visible_ || !interactive_ || !frame_.contains(point)) return nullptr;
    for (auto it = children_.rbegin(); it != children_.rend(); ++it) {
        if (View* target = (*it)->hitTest(point)) return target;
    }
    return acceptsInput() ? this : nullptr;
}

View* ViewGroup::findView(ViewId id) {
    if (View* result = View::findView(id)) return result;
    for (auto& child : children_) {
        if (View* result = child->findView(id)) return result;
    }
    return nullptr;
}

void ViewGroup::collectWebComponents(std::vector<WebComponentDescriptor>& components,
                                     const Rect& clip) const {
    Rect childClip;
    if (visible() && !clip.empty()) {
        const float left = std::max(frame().left(), clip.left());
        const float top = std::max(frame().top(), clip.top());
        const float right = std::min(frame().right(), clip.right());
        const float bottom = std::min(frame().bottom(), clip.bottom());
        childClip = Rect{left, top, std::max(0.0F, right - left), std::max(0.0F, bottom - top)};
    }
    // 空裁剪仍保留子节点身份，让平台区分暂时隐藏和从 ViewTree 移除。
    for (const auto& child : children_) child->collectWebComponents(components, childClip);
}

void ViewGroup::clearDirty() {
    View::clearDirty();
    for (auto& child : children_) child->clearDirty();
}

void Column::setPadding(Insets padding) {
    padding_ = padding;
    requestLayout();
}

void Column::setSpacing(float spacing) {
    spacing_ = spacing;
    requestLayout();
}

Size Column::measure(const Constraints& constraints) {
    const float contentMaxWidth = std::max(0.0F, constraints.maxWidth - padding_.horizontal());
    const float contentMaxHeight = std::max(0.0F, constraints.maxHeight - padding_.vertical());
    Size desired;
    int visibleCount = 0;
    for (auto& child : children_) {
        if (!child->visible()) continue;
        const auto& params = child->layoutParams();
        const Size size = child->measure(Constraints{
            0.0F,
            std::max(0.0F, contentMaxWidth - params.margin.horizontal()),
            0.0F,
            std::max(0.0F, contentMaxHeight - params.margin.vertical()),
        });
        desired.width = std::max(desired.width, size.width + params.margin.horizontal());
        if (params.weight <= 0.0F) desired.height += size.height + params.margin.vertical();
        ++visibleCount;
    }
    if (visibleCount > 1) desired.height += spacing_ * static_cast<float>(visibleCount - 1);
    desired.width += padding_.horizontal();
    desired.height += padding_.vertical();
    measuredSize_ = Size{
        resolve(layoutParams_.width, constraints.minWidth, constraints.maxWidth, desired.width),
        resolve(layoutParams_.height, constraints.minHeight, constraints.maxHeight, desired.height),
    };
    return measuredSize_;
}

void Column::layout(const Rect& frame) {
    View::layout(frame);
    const float contentX = frame_.x + padding_.left;
    const float contentWidth = std::max(0.0F, frame_.width - padding_.horizontal());
    const float contentHeight = std::max(0.0F, frame_.height - padding_.vertical());
    int visibleCount = 0;
    float fixedHeight = 0.0F;
    float totalWeight = 0.0F;
    for (auto& child : children_) {
        if (!child->visible()) continue;
        ++visibleCount;
        const auto& params = child->layoutParams();
        if (params.weight > 0.0F) {
            totalWeight += params.weight;
        } else {
            fixedHeight += child->measuredSize().height + params.margin.vertical();
        }
    }
    const float spacing = visibleCount > 1 ? spacing_ * static_cast<float>(visibleCount - 1) : 0.0F;
    const float weightedHeight = std::max(0.0F, contentHeight - fixedHeight - spacing);
    float y = frame_.y + padding_.top;
    for (auto& child : children_) {
        if (!child->visible()) continue;
        const auto& params = child->layoutParams();
        y += params.margin.top;
        const float childHeight = params.weight > 0.0F && totalWeight > 0.0F
            ? weightedHeight * params.weight / totalWeight
            : child->measuredSize().height;
        const float availableWidth = std::max(0.0F, contentWidth - params.margin.horizontal());
        const float childWidth = params.width.mode == SizeMode::MatchParent
            ? availableWidth
            : std::min(child->measuredSize().width, availableWidth);
        child->layout(Rect{contentX + params.margin.left, y, childWidth, childHeight});
        y += childHeight + params.margin.bottom + spacing_;
    }
}

void Row::setPadding(Insets padding) {
    padding_ = padding;
    requestLayout();
}

void Row::setSpacing(float spacing) {
    spacing_ = spacing;
    requestLayout();
}

Size Row::measure(const Constraints& constraints) {
    const float contentMaxWidth = std::max(0.0F, constraints.maxWidth - padding_.horizontal());
    const float contentMaxHeight = std::max(0.0F, constraints.maxHeight - padding_.vertical());
    Size desired;
    int visibleCount = 0;
    for (const auto& child : children_) {
        if (!child->visible()) continue;
        const auto& params = child->layoutParams();
        const Size size = child->measure(Constraints{
            0.0F,
            std::max(0.0F, contentMaxWidth - params.margin.horizontal()),
            0.0F,
            std::max(0.0F, contentMaxHeight - params.margin.vertical()),
        });
        if (params.weight <= 0.0F) desired.width += size.width + params.margin.horizontal();
        desired.height = std::max(desired.height, size.height + params.margin.vertical());
        ++visibleCount;
    }
    if (visibleCount > 1) desired.width += spacing_ * static_cast<float>(visibleCount - 1);
    desired.width += padding_.horizontal();
    desired.height += padding_.vertical();
    measuredSize_ = Size{
        resolve(layoutParams_.width, constraints.minWidth, constraints.maxWidth, desired.width),
        resolve(layoutParams_.height, constraints.minHeight, constraints.maxHeight, desired.height),
    };
    return measuredSize_;
}

void Row::layout(const Rect& frame) {
    View::layout(frame);
    const float contentY = frame_.y + padding_.top;
    const float contentWidth = std::max(0.0F, frame_.width - padding_.horizontal());
    const float contentHeight = std::max(0.0F, frame_.height - padding_.vertical());
    int visibleCount = 0;
    float fixedWidth = 0.0F;
    float totalWeight = 0.0F;
    for (const auto& child : children_) {
        if (!child->visible()) continue;
        ++visibleCount;
        const auto& params = child->layoutParams();
        if (params.weight > 0.0F) {
            totalWeight += params.weight;
        } else {
            fixedWidth += child->measuredSize().width + params.margin.horizontal();
        }
    }
    const float spacing = visibleCount > 1 ? spacing_ * static_cast<float>(visibleCount - 1) : 0.0F;
    const float weightedWidth = std::max(0.0F, contentWidth - fixedWidth - spacing);
    float x = frame_.x + padding_.left;
    for (const auto& child : children_) {
        if (!child->visible()) continue;
        const auto& params = child->layoutParams();
        x += params.margin.left;
        const float childWidth = params.weight > 0.0F && totalWeight > 0.0F
            ? weightedWidth * params.weight / totalWeight
            : child->measuredSize().width;
        const float availableHeight = std::max(0.0F, contentHeight - params.margin.vertical());
        const float childHeight = params.height.mode == SizeMode::MatchParent
            ? availableHeight
            : std::min(child->measuredSize().height, availableHeight);
        child->layout(Rect{x, contentY + params.margin.top, childWidth, childHeight});
        x += childWidth + params.margin.right + spacing_;
    }
}

Size Stack::measure(const Constraints& constraints) {
    return ViewGroup::measure(constraints);
}

void Stack::layout(const Rect& frame) {
    View::layout(frame);
    for (auto& child : children_) {
        if (!child->visible()) continue;
        const auto& params = child->layoutParams();
        const float width = params.width.mode == SizeMode::MatchParent
            ? frame_.width - params.margin.horizontal()
            : child->measuredSize().width;
        const float height = params.height.mode == SizeMode::MatchParent
            ? frame_.height - params.margin.vertical()
            : child->measuredSize().height;
        child->layout(Rect{
            frame_.x + (frame_.width - width) * 0.5F + params.margin.left - params.margin.right,
            frame_.y + (frame_.height - height) * 0.5F + params.margin.top - params.margin.bottom,
            std::max(0.0F, width),
            std::max(0.0F, height),
        });
    }
}

TextView::TextView(ViewId id, std::string text, float textSize)
    : View(id), text_(std::move(text)), textSize_(textSize) {}

void TextView::setText(std::string text) {
    if (text_ == text) return;
    text_ = std::move(text);
    markDirty(DirtyLayout | DirtyPaint);
}

void TextView::setTextColor(Color color) {
    textColor_ = color;
    invalidate();
}

void TextView::setTextSize(float size) {
    textSize_ = size;
    markDirty(DirtyLayout | DirtyPaint);
}

void TextView::setTextAlign(TextAlign align) {
    align_ = align;
    invalidate();
}

void TextView::setBold(bool bold) {
    bold_ = bold;
    invalidate();
}

Size TextView::measure(const Constraints& constraints) {
    float textWidth = static_cast<float>(text_.size()) * textSize_ * 0.55F;
    if (textMeasurer_) {
        const float measured = textMeasurer_(text_, textSize_, bold_);
        if (std::isfinite(measured)) textWidth = std::max(0.0F, measured);
    }
    const Size desired{textWidth, textSize_ * 1.45F};
    measuredSize_ = Size{
        resolve(layoutParams_.width, constraints.minWidth, constraints.maxWidth, desired.width),
        resolve(layoutParams_.height, constraints.minHeight, constraints.maxHeight, desired.height),
    };
    return measuredSize_;
}

void TextView::onDraw(Canvas& canvas) const {
    canvas.drawText(frame_, text_, textColor_, textSize_, align_, bold_);
}

Button::Button(ViewId id, std::string text, float textSize)
    : TextView(id, std::move(text), textSize) {
    background_ = Color::rgba(42, 93, 190);
    textColor_ = Color::rgba(255, 255, 255);
    align_ = TextAlign::Center;
    bold_ = true;
    cornerRadius_ = 12.0F;
}

void Button::setOnClick(std::function<void()> onClick) {
    onClick_ = std::move(onClick);
}

void Button::setEnabled(bool enabled) {
    if (enabled_ == enabled) return;
    enabled_ = enabled;
    if (!enabled_) setPressed(false);
    invalidate();
}

bool Button::onPointerEvent(const PointerEvent& event) {
    if (!enabled_) return false;
    switch (event.action) {
        case PointerAction::Down:
            setPressed(true);
            return true;
        case PointerAction::Move:
            setPressed(frame_.contains(event.position));
            return true;
        case PointerAction::Up: {
            const bool click = pressed_ && frame_.contains(event.position);
            setPressed(false);
            if (click && onClick_) onClick_();
            return true;
        }
        case PointerAction::Cancel:
            setPressed(false);
            return true;
    }
    return false;
}

Color Button::backgroundForDraw() const {
    if (!enabled_) return Color::rgba(150, 155, 165);
    return pressed_ ? Color::rgba(28, 65, 140) : background_;
}

void Button::setPressed(bool pressed) {
    if (pressed_ == pressed) return;
    pressed_ = pressed;
    invalidate();
}

void RenderView::onDraw(Canvas& canvas) const {
    if (renderer_) renderer_(canvas, frame_);
}

} // namespace svk
