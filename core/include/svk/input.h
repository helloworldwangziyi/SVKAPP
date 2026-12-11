#pragma once

#include "svk/geometry.h"

#include <cstdint>

namespace svk {

class View;

enum class PointerAction { Down, Move, Up, Cancel };

struct PointerEvent {
    PointerAction action = PointerAction::Cancel;
    int32_t pointerId = 0;
    Point position;
    double timeSeconds = 0.0;
};

// InputDispatcher 只在宿主 UI 线程调用。Down 命中的 View 拥有整段会话，导航或销毁前必须 cancel。
class InputDispatcher {
public:
    ~InputDispatcher();

    void setRoot(View* root);
    bool dispatch(const PointerEvent& event);
    void cancel(double timeSeconds = 0.0);

    bool active() const { return target_ != nullptr; }
    int32_t pointerId() const { return pointerId_; }
    uint64_t gestureGeneration() const { return gestureGeneration_; }
    View* target() const { return target_; }

private:
    View* root_ = nullptr;
    View* target_ = nullptr;
    int32_t pointerId_ = -1;
    int32_t rejectedPointerId_ = -1;
    uint64_t gestureGeneration_ = 0;
};

} // namespace svk
