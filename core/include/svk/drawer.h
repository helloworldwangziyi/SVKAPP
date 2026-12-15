#pragma once

#include "svk/view.h"

#include <functional>
#include <string>
#include <vector>

namespace svk {

enum class DrawerEdge { Start, End };

// Scene 持有的右侧或左侧 Overlay 抽屉。App 只配置位置、标题和菜单项；
// 动画、遮罩、命中、关闭、返回和帧需求均由本类处理，所有接口仅在 UI 线程调用。
class DrawerView final : public ViewGroup {
public:
    DrawerView(ViewId id, float density, ViewId titleId, std::string title,
               DrawerEdge edge = DrawerEdge::End);

    void setWidthRatio(float ratio);
    // 顶栏等不希望被抽屉覆盖的高度，使用物理像素；遮罩从该偏移下方开始。
    void setBodyTopOffset(float offset);
    Button& addItem(ViewId id, const std::string& text, std::function<void()> onClick);

    void setOpen(bool open, double timeSeconds);
    void toggle(double timeSeconds);
    // 已打开或正在开合时消费返回并启动关闭；完全关闭时返回 false。
    bool handleBack();
    void advance(double timeSeconds);
    void cancelMotion() override;
    bool needsFrame() const override { return animating_; }
    bool open() const { return target_ > 0.5F; }
    float progress() const { return progress_; }

    // Application 在所属 Scene 根布局后调用，sceneFrame 使用同一宿主坐标系。
    void layoutOverlay(const Rect& sceneFrame);
    // Scene 的 Overlay 绘制阶段调用，不操作平台资源。
    void drawOverlay(Canvas& canvas) const override;

    View* hitTest(Point point) override;
    bool acceptsInput() const override { return true; }
    bool onPointerEvent(const PointerEvent& event) override;

private:
    float density_;
    DrawerEdge edge_;
    float widthRatio_ = 0.34F;
    float bodyTopOffset_ = 0.0F;
    Rect bodyFrame_;
    TextView* title_ = nullptr;
    std::vector<Button*> items_;

    float progress_ = 0.0F;
    float animationStart_ = 0.0F;
    float target_ = 0.0F;
    double animationStartTime_ = 0.0;
    double lastTime_ = 0.0;
    bool animating_ = false;
    bool dismissOnUp_ = false;
};

} // namespace svk
