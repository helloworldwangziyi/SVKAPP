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
    void setOnPageChanged(std::function<void(int)> listener);
    void animateToPage(int page, double timeSeconds);
    int selectedPage() const { return pager_.selectedPage(); }
    float progress() const { return pager_.progress(); }

    Size measure(const Constraints& constraints) override;
    void layout(const Rect& frame) override;
    void draw(Canvas& canvas) const override;
    void drawOverlay(Canvas& canvas) const override;
    void advanceFrame(double timeSeconds) override;
    bool needsFrame() const override;
    void cancelMotion() override;

    bool acceptsInput() const override { return true; }
    bool onPointerEvent(const PointerEvent& event) override;
    bool onInterceptPointerEvent(const PointerEvent& event) override;

private:
    int pageCount_;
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
