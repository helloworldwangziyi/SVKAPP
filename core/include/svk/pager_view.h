#pragma once

#include "svk/pager.h"
#include "svk/view.h"

#include <functional>
#include <memory>

namespace svk {

// 固定页数的横向分页容器。页面由 addPage() 按顺序注入且由本容器唯一持有；
// 子页负责纵向滚动，PagerView 通过输入分发器的父拦截只接管横向手势。
class PagerView final : public ViewGroup {
public:
    PagerView(ViewId id, int pageCount);

    // 空 page 或页数超过构造时的 pageCount 会抛出 std::invalid_argument，不接管该节点。
    View& addPage(std::unique_ptr<View> page);
    // listener 在 UI 线程接收新的逻辑目标页，调用时不拥有容器；可在回调中更新 Tab 样式。
    void setOnPageChanged(std::function<void(int)> listener);
    // 设置选中页两侧需要隐藏准备的页数；默认 0，负值按 0，超过页数时夹取到最大可用范围。
    // 只提前创建平台组件，不改变子页绘制、命中或布局，也不形成额外页面缓存。
    void setOffscreenPageLimit(int limit);
    // 取消各子页运动后切到目标页；目标可跨多页，动画期间由 advanceFrame 统一推进。
    void animateToPage(int page, double timeSeconds);
    int selectedPage() const { return pager_.selectedPage(); }
    float progress() const { return pager_.progress(); }

    Size measure(const Constraints& constraints) override;
    void layout(const Rect& frame) override;
    void draw(Canvas& canvas) const override;
    void drawOverlay(Canvas& canvas) const override;
    // 可见页输出普通描述，预取范围内的裁剪页输出 preload 描述；不设置 transitionPreload。
    void collectWebComponents(std::vector<WebComponentDescriptor>& components,
                              const Rect& clip) const override;
    void advanceFrame(double timeSeconds) override;
    bool needsFrame() const override;
    void cancelMotion() override;

    bool acceptsInput() const override { return true; }
    bool onPointerEvent(const PointerEvent& event) override;
    bool onInterceptPointerEvent(const PointerEvent& event) override;

private:
    int pageCount_;
    int offscreenPageLimit_ = 0;
    PagerModel pager_;
    std::function<void(int)> onPageChanged_;
    bool downInside_ = false;
    bool horizontalDrag_ = false;
    Point startPosition_;
    Point lastPosition_;
    float horizontalVelocity_ = 0.0F;
    double lastEventTime_ = 0.0;
};

} // namespace svk
