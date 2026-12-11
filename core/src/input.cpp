#include "svk/input.h"

#include "svk/view.h"

namespace svk {

InputDispatcher::~InputDispatcher() {
    cancel();
}

void InputDispatcher::setRoot(View* root) {
    if (root_ == root) return;
    cancel();
    root_ = root;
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
        if (root_ == nullptr) return false;
        target_ = root_->hitTest(event.position);
        if (target_ == nullptr) return false;
        pointerId_ = event.pointerId;
        ++gestureGeneration_;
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
        target_ = nullptr;
        pointerId_ = -1;
        return target->onPointerEvent(event);
    }
    if (event.action == PointerAction::Cancel) {
        cancel(event.timeSeconds);
        return true;
    }
    return target->onPointerEvent(event);
}

void InputDispatcher::cancel(double timeSeconds) {
    if (target_ == nullptr) return;
    View* target = target_;
    const int32_t pointerId = pointerId_;
    target_ = nullptr;
    pointerId_ = -1;
    ++gestureGeneration_;
    target->onPointerEvent(PointerEvent{PointerAction::Cancel, pointerId, Point{}, timeSeconds});
}

} // namespace svk
