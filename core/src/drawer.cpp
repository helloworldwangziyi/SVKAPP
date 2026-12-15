#include "svk/drawer.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

namespace svk {
namespace {

float easeOutCubic(float value) {
    const float inverse = 1.0F - value;
    return 1.0F - inverse * inverse * inverse;
}

class DrawerItemView final : public Button {
public:
    DrawerItemView(ViewId id, const std::string& text, float density, std::function<void()> onClick)
        : Button(id, text, 16.0F * density), density_(density) {
        setBackground(Color::rgba(237, 231, 248));
        setCornerRadius(9.0F * density_);
        setOnClick(std::move(onClick));
    }

protected:
    void onDraw(Canvas& canvas) const override {
        canvas.drawRect(frame_, backgroundForDraw(), cornerRadius_);
        canvas.drawText(Rect{frame_.x + 12.0F * density_, frame_.y,
                             std::max(0.0F, frame_.width - 24.0F * density_), frame_.height},
                        text(), Color::rgba(75, 58, 105), 16.0F * density_, TextAlign::Left, false);
    }

private:
    float density_;
};

} // namespace

DrawerView::DrawerView(ViewId id, float density, ViewId titleId, std::string title, DrawerEdge edge)
    : ViewGroup(id), density_(density), edge_(edge) {
    background_ = Color::rgba(250, 249, 255);
    auto titleView = std::make_unique<TextView>(titleId, std::move(title), 21.0F * density_);
    titleView->setTextColor(Color::rgba(62, 43, 100));
    titleView->setBold(true);
    title_ = static_cast<TextView*>(&addChild(std::move(titleView)));
}

void DrawerView::setWidthRatio(float ratio) {
    const float updated = clamp(ratio, 0.0F, 1.0F);
    if (widthRatio_ == updated) return;
    widthRatio_ = updated;
    markDirty(DirtyLayout | DirtyPaint);
}

void DrawerView::setBodyTopOffset(float offset) {
    const float updated = std::max(0.0F, offset);
    if (bodyTopOffset_ == updated) return;
    bodyTopOffset_ = updated;
    markDirty(DirtyLayout | DirtyPaint);
}

Button& DrawerView::addItem(ViewId id, const std::string& text, std::function<void()> onClick) {
    auto item = std::make_unique<DrawerItemView>(id, text, density_, std::move(onClick));
    auto& result = addChild(std::move(item));
    items_.push_back(static_cast<Button*>(&result));
    return *items_.back();
}

void DrawerView::setOpen(bool open, double timeSeconds) {
    animationStart_ = progress_;
    target_ = open ? 1.0F : 0.0F;
    animationStartTime_ = timeSeconds;
    lastTime_ = timeSeconds;
    animating_ = true;
    dismissOnUp_ = false;
    markDirty(DirtyLayout | DirtyPaint);
}

void DrawerView::toggle(double timeSeconds) {
    setOpen(target_ < 0.5F, timeSeconds);
}

bool DrawerView::handleBack() {
    if (target_ <= 0.5F && progress_ <= 0.0001F) return false;
    setOpen(false, lastTime_);
    return true;
}

void DrawerView::advance(double timeSeconds) {
    lastTime_ = timeSeconds;
    if (!animating_) return;
    const float t = clamp(static_cast<float>((timeSeconds - animationStartTime_) / 0.22), 0.0F, 1.0F);
    progress_ = animationStart_ + (target_ - animationStart_) * easeOutCubic(t);
    if (t >= 1.0F) animating_ = false;
    markDirty(DirtyLayout | DirtyPaint);
}

void DrawerView::cancelMotion() {
    if (!animating_) return;
    progress_ = target_;
    animating_ = false;
    markDirty(DirtyLayout | DirtyPaint);
}

void DrawerView::layoutOverlay(const Rect& sceneFrame) {
    bodyFrame_ = Rect{sceneFrame.x, sceneFrame.y + bodyTopOffset_, sceneFrame.width,
                      std::max(0.0F, sceneFrame.height - bodyTopOffset_)};
    const float visibleWidth = sceneFrame.width * widthRatio_ * progress_;
    const float left = edge_ == DrawerEdge::End ? sceneFrame.right() - visibleWidth : sceneFrame.x;
    View::layout(Rect{left, bodyFrame_.y, visibleWidth, bodyFrame_.height});
    title_->layout(Rect{left + 18.0F * density_, frame_.y + 20.0F * density_,
                        std::max(0.0F, visibleWidth - 36.0F * density_), 42.0F * density_});
    for (size_t index = 0; index < items_.size(); ++index) {
        items_[index]->layout(Rect{left + 16.0F * density_,
                                  bodyFrame_.y + (82.0F + 58.0F * static_cast<float>(index)) * density_,
                                  std::max(0.0F, visibleWidth - 32.0F * density_), 46.0F * density_});
    }
}

void DrawerView::drawOverlay(Canvas& canvas) const {
    if (!visible() || progress_ <= 0.0001F) return;
    canvas.drawRect(bodyFrame_, Color::rgba(20, 24, 34, static_cast<uint8_t>(80.0F * progress_)));
    ViewGroup::draw(canvas);
}

View* DrawerView::hitTest(Point point) {
    if (!visible() || !interactive() || progress_ <= 0.0001F || !bodyFrame_.contains(point)) return nullptr;
    if (frame_.contains(point)) {
        if (View* target = ViewGroup::hitTest(point)) return target;
    }
    return this;
}

bool DrawerView::onPointerEvent(const PointerEvent& event) {
    if (event.action == PointerAction::Down) {
        dismissOnUp_ = !frame_.contains(event.position);
        return true;
    }
    if (event.action == PointerAction::Up) {
        if (dismissOnUp_ && !frame_.contains(event.position)) setOpen(false, event.timeSeconds);
        dismissOnUp_ = false;
        return true;
    }
    if (event.action == PointerAction::Cancel) dismissOnUp_ = false;
    return true;
}

} // namespace svk
