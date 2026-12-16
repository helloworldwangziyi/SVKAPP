#pragma once

#include "svk/scroll.h"
#include "svk/view.h"

#include <functional>
#include <memory>
#include <optional>

namespace svk {

enum class ScrollContentMode {
    // 自绘内容按偏移平移，适合普通 View 子树。
    Translated,
    // 内容视口保持不动，通过回调同步平台组件的页内偏移。
    ViewportOffset,
};

// 纵向滚动容器，唯一内容节点由构造参数或 ListView 注入，容器不拥有平台资源。
// 所有接口在所属 Scene 的 UI 线程调用；嵌套 consumer 负责跨容器消费顺序，
// 可通过 scrollContentBy() 更新本层，返回 false 表示整段位移均未产生运动。
class ScrollView : public ViewGroup {
public:
    using ScrollConsumer = std::function<bool(ScrollView&, float)>;

    ScrollView(ViewId id, float density, std::unique_ptr<View> content = nullptr);

    void setContentScrollMode(ScrollContentMode mode);
    void setScrollConsumer(ScrollConsumer consumer);
    void setOnOffsetChanged(std::function<void(float)> listener);
    // 显式内容高度用于远程文档等测量时尚未知的内容；恢复测量模式后使用内容 View 的高度。
    void setContentExtent(float extent);
    void useMeasuredContentExtent();
    void setScrollbarVisible(bool visible);
    // decay 为指数衰减参数；maximumVelocity 小于等于 0 时不限制惯性初速。
    void setFlingConfig(float decay, float maximumVelocity);

    float offset() const { return scroll_.offset(); }
    float contentExtent() const { return scroll_.contentExtent(); }
    float viewportExtent() const { return scroll_.viewportExtent(); }
    float maxOffset() const { return scroll_.maxOffset(); }
    void setOffset(float offset);
    bool scrollBy(float delta);
    // 只滚动本层并返回实际消费位移；嵌套 consumer 用它避免递归调用外层策略。
    float scrollContentBy(float delta);

    Size measure(const Constraints& constraints) override;
    void layout(const Rect& frame) override;
    void drawOverlay(Canvas& canvas) const override;
    void advanceFrame(double timeSeconds) override;
    bool needsFrame() const override;
    void cancelMotion() override;

    bool acceptsInput() const override { return true; }
    bool onPointerEvent(const PointerEvent& event) override;
    bool onInterceptPointerEvent(const PointerEvent& event) override;

protected:
    // 仅供容器子类在构造期间安装唯一内容节点，运行期更换需先取消相关输入会话。
    void setContent(std::unique_ptr<View> content);

private:
    void updateExtents();
    void applyOffset();
    void drawScrollbar(Canvas& canvas) const;

    float density_;
    ScrollContentMode contentMode_ = ScrollContentMode::Translated;
    ScrollConsumer consumer_;
    std::function<void(float)> onOffsetChanged_;
    std::optional<float> explicitContentExtent_;
    std::optional<float> appliedOffset_;
    ScrollModel scroll_;
    FlingModel fling_;
    float measuredContentExtent_ = 0.0F;
    float resumeOffset_ = 0.0F;
    float flingDecay_ = 5.0F;
    float maximumFlingVelocity_ = 0.0F;
    bool scrollbarVisible_ = false;
    bool downInside_ = false;
    bool dragging_ = false;
    bool verticalDrag_ = false;
    Point lastPosition_;
    float verticalVelocity_ = 0.0F;
    double lastEventTime_ = 0.0;
};

// 以 Column 组合条目的最小列表容器；条目仍由 ViewTree 唯一持有，首版不做回收或虚拟化。
class ListView final : public ScrollView {
public:
    ListView(ViewId id, ViewId contentId, float density);

    View& addItem(std::unique_ptr<View> item);
    View& insertItem(size_t index, std::unique_ptr<View> item);
    std::unique_ptr<View> removeItem(ViewId id);
    bool moveItem(ViewId id, size_t index);
    void setPadding(Insets padding);
    void setSpacing(float spacing);

private:
    Column* items_ = nullptr;
};

} // namespace svk
