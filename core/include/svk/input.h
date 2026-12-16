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
    // 固定宿主坐标中的物理像素位置，不随 Header、分页或 Web 内容滚动改变原点。
    Point position;
    // 与帧回调使用同一宿主时钟，单位秒；速度采样和动画共用该时间轴。
    double timeSeconds = 0.0;
    // 由分发器在 Move 时填入。平台只传原始事件，不自行覆盖手势方向。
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

// InputDispatcher 只在宿主 UI 线程调用。Down 命中的 View 拥有整段会话，
// 后续 Move/Up/Cancel 不重新命中；导航、根节点更换或销毁前必须 cancel。
// root 和 target 都是借用指针，其所有者必须保证在取消或销毁分发器前对象仍有效。
class InputDispatcher {
public:
    explicit InputDispatcher(float density = 1.0F) : density_(density) {}
    ~InputDispatcher();

    // 根节点变化会先取消旧会话。传入 nullptr 只清空输入入口，不取得 root 所有权。
    void setRoot(View* root);
    // Overlay 与 root 同属一个 Scene，生命周期由 Scene 保证；新 Down 先命中 Overlay，再命中 root。
    // 已建立的输入会话不重新命中，Overlay 变化会先取消旧会话。
    void setOverlay(View* overlay);
    // 返回目标是否接收事件；第二根手指会取消当前会话，并封锁到该手指抬起。
    // Down 固定最深层命中目标。父容器只能在 Move 锁轴后拦截，分发器先取消原子节点，
    // 再向新目标补发 Down 和当前 Move；未发生拦截的 Up 仍交给原目标形成点击。
    bool dispatch(const PointerEvent& event);
    // 联动 Web 用此入口提交完整序列。Pending 保留网页点击且暂不滚动 Scene；
    // Scene 接管时平台取消网页手势，Web 表示网页独占，本段不再转交 Scene。
    GestureOwner dispatchWeb(const PointerEvent& event, WebHit hit);
    // 幂等取消。目标先失效再收到 Cancel，防止 Cancel 回调重入时已销毁对象仍被记录为所有者。
    void cancel(double timeSeconds = 0.0);

    bool active() const { return target_ != nullptr; }
    int32_t pointerId() const { return pointerId_; }
    // 每次成功 Down 和 Cancel 都递增，用于识别旧输入会话。
    uint64_t gestureGeneration() const { return gestureGeneration_; }
    View* target() const { return target_; }

private:
    float density_;
    DragGesture drag_;
    GestureOwner webOwner_ = GestureOwner::Web;
    PointerEvent downEvent_;
    View* root_ = nullptr;
    View* overlay_ = nullptr;
    View* target_ = nullptr;
    int32_t pointerId_ = -1;
    int32_t rejectedPointerId_ = -1;
    uint64_t gestureGeneration_ = 0;
};

} // namespace svk
