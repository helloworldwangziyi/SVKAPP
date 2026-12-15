#include "svk/input.h"

#include "svk/view.h"

#include <vector>

namespace svk {
namespace {

std::vector<ViewGroup*> interceptionChain(View* target) {
    std::vector<ViewGroup*> chain;
    for (ViewGroup* parent = target->parent(); parent != nullptr; parent = parent->parent()) {
        chain.push_back(parent);
    }
    return {chain.rbegin(), chain.rend()};
}

} // namespace

void DragGesture::begin(Point origin, float density) {
    origin_ = origin;
    slop_ = 8.0F * density;
    axis_ = DragAxis::Pending;
}

DragAxis DragGesture::move(Point position) {
    if (axis_ != DragAxis::Pending) return axis_;
    const float dx = std::abs(position.x - origin_.x);
    const float dy = std::abs(position.y - origin_.y);
    if (std::max(dx, dy) >= slop_) axis_ = dx > dy ? DragAxis::Horizontal : DragAxis::Vertical;
    return axis_;
}

InputDispatcher::~InputDispatcher() {
    cancel();
}

void InputDispatcher::setRoot(View* root) {
    if (root_ == root) return;
    cancel();
    root_ = root;
}

void InputDispatcher::setOverlay(View* overlay) {
    if (overlay_ == overlay) return;
    cancel();
    overlay_ = overlay;
}

bool InputDispatcher::dispatch(const PointerEvent& event) {
    if (event.action == PointerAction::Down) {
        if (rejectedPointerId_ >= 0) return false;
        if (target_ != nullptr) {
            // 多指冲突取消整段会话；新指针必须抬起后才能重新命中，避免取消后又点击。
            cancel(event.timeSeconds);
            rejectedPointerId_ = event.pointerId;
            return false;
        }
        if (root_ == nullptr && overlay_ == nullptr) return false;
        webOwner_ = GestureOwner::Web;
        target_ = overlay_ != nullptr ? overlay_->hitTest(event.position) : nullptr;
        if (target_ == nullptr && root_ != nullptr) target_ = root_->hitTest(event.position);
        if (target_ == nullptr) return false;
        pointerId_ = event.pointerId;
        downEvent_ = event;
        drag_.begin(event.position, density_);
        ++gestureGeneration_;
        for (ViewGroup* ancestor : interceptionChain(target_)) ancestor->onInterceptPointerEvent(event);
        if (!target_->onPointerEvent(event)) {
            target_ = nullptr;
            pointerId_ = -1;
            return false;
        }
        return true;
    }

    if (rejectedPointerId_ >= 0) {
        if ((event.action == PointerAction::Up || event.action == PointerAction::Cancel) &&
            event.pointerId == rejectedPointerId_) {
            rejectedPointerId_ = -1;
        }
        return false;
    }
    if (target_ == nullptr || event.pointerId != pointerId_) return false;
    View* target = target_;
    if (event.action == PointerAction::Up) {
        // Up 回调可能同步请求导航；先结束会话，避免旧目标在回调期间仍是活动所有者。
        webOwner_ = GestureOwner::Web;
        target_ = nullptr;
        pointerId_ = -1;
        return target->onPointerEvent(event);
    }
    if (event.action == PointerAction::Cancel) {
        cancel(event.timeSeconds);
        return true;
    }
    auto move = event;
    move.axis = drag_.move(event.position);
    for (ViewGroup* ancestor : interceptionChain(target)) {
        if (!ancestor->onInterceptPointerEvent(move)) continue;
        target->onPointerEvent(PointerEvent{PointerAction::Cancel, pointerId_, event.position, event.timeSeconds});
        target_ = ancestor;
        if (!target_->onPointerEvent(downEvent_)) {
            target_ = nullptr;
            pointerId_ = -1;
            return false;
        }
        return target_->onPointerEvent(move);
    }
    return target->onPointerEvent(move);
}

GestureOwner InputDispatcher::dispatchWeb(const PointerEvent& event, WebHit hit) {
    if (event.action == PointerAction::Down) {
        // 立即打断惯性，保留真实按下时刻。尚未判定时不产生滚动或点击。
        webOwner_ = dispatch(event) ? GestureOwner::Pending : GestureOwner::Web;
        return webOwner_;
    }
    if (rejectedPointerId_ >= 0) {
        dispatch(event);
        return GestureOwner::Web;
    }
    if (!active() || event.pointerId != pointerId_) return GestureOwner::Web;
    if (webOwner_ == GestureOwner::Pending) {
        if (event.action != PointerAction::Move) {
            cancel(event.timeSeconds);
            return GestureOwner::Web;
        }
        const auto axis = drag_.move(event.position);
        if (axis == DragAxis::Pending || (axis == DragAxis::Horizontal && hit == WebHit::Unknown)) {
            return GestureOwner::Pending;
        }
        if (axis == DragAxis::Horizontal && hit == WebHit::Horizontal) {
            cancel(event.timeSeconds);
            return GestureOwner::Web;
        }
        webOwner_ = GestureOwner::Scene;
    }
    if (webOwner_ != GestureOwner::Scene) return GestureOwner::Web;
    dispatch(event);
    return GestureOwner::Scene;
}

void InputDispatcher::cancel(double timeSeconds) {
    rejectedPointerId_ = -1;
    webOwner_ = GestureOwner::Web;
    if (target_ == nullptr) return;
    View* target = target_;
    const int32_t pointerId = pointerId_;
    target_ = nullptr;
    pointerId_ = -1;
    ++gestureGeneration_;
    target->onPointerEvent(PointerEvent{PointerAction::Cancel, pointerId, Point{}, timeSeconds});
}

} // namespace svk
