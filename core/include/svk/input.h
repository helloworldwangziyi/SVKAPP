#pragma once

#include "svk/geometry.h"

#include <cstdint>

namespace svk {

class View;

enum class PointerAction { Down, Move, Up, Cancel };
enum class DragAxis { Pending, Horizontal, Vertical };
// 与 JNI / N-API 约定的值。网页命中结果可以晚于第一个 Move 到达。
enum class WebHit { Unknown = 0, Content = 1, Horizontal = 2 };
enum class GestureOwner { Pending = 0, Web = 1, Scene = 2 };

struct PointerEvent {
    PointerAction action = PointerAction::Cancel;
    int32_t pointerId = 0;
    Point position;
    double timeSeconds = 0.0;
    // 由分发器在 Move 时填入。平台只传固定宿主坐标，不能使用随内容移动的局部坐标。
    DragAxis axis = DragAxis::Pending;
};

// 每个分发器持有一份，UI 线程在 Down 重置，Move 首次越过阈值时锁轴，直到下一次 Down。
class DragGesture {
public:
    void begin(Point origin, float density);
    DragAxis move(Point position);

private:
    Point origin_;
    float slop_ = 0.0F;
    DragAxis axis_ = DragAxis::Pending;
};

// InputDispatcher 只在宿主 UI 线程调用。Down 命中的 View 拥有整段会话，导航或销毁前必须 cancel。
class InputDispatcher {
public:
    explicit InputDispatcher(float density = 1.0F) : density_(density) {}
    ~InputDispatcher();

    void setRoot(View* root);
    bool dispatch(const PointerEvent& event);
    // 联动 Web 用此入口提交完整序列。Pending 保留网页点击，Scene 接管时平台取消网页手势。
    // 无接收者或网页独占时返回 Web，不再向 Scene 转交这段手势。
    GestureOwner dispatchWeb(const PointerEvent& event, WebHit hit);
    void cancel(double timeSeconds = 0.0);

    bool active() const { return target_ != nullptr; }
    int32_t pointerId() const { return pointerId_; }
    uint64_t gestureGeneration() const { return gestureGeneration_; }
    View* target() const { return target_; }

private:
    float density_;
    DragGesture drag_;
    GestureOwner webOwner_ = GestureOwner::Web;
    View* root_ = nullptr;
    View* target_ = nullptr;
    int32_t pointerId_ = -1;
    int32_t rejectedPointerId_ = -1;
    uint64_t gestureGeneration_ = 0;
};

} // namespace svk
