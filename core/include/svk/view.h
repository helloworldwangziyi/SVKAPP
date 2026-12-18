#pragma once

#include "svk/canvas.h"
#include "svk/input.h"
#include "svk/platform_component.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace svk {

// View 的稳定语义身份，用于节点查找、输入诊断以及与 RouteId 组成平台资源键。
// 它不表示对象地址、布局位置或导航实例；应用可用枚举为各自节点定义有意义的名称。
using ViewId = uint64_t;
// UI 线程同步返回单行文本的实际物理像素宽度；非有限结果由 TextView 使用内置近似值降级。
using TextMeasurer = std::function<float(const std::string&, float, bool)>;

enum DirtyFlags : uint8_t {
    DirtyNone = 0,
    // 结构、约束或几何变化，需要重新 measure/layout。
    DirtyLayout = 1U << 0U,
    // 自绘内容变化，需要重建主 Canvas 或 Overlay。
    DirtyPaint = 1U << 1U,
    // 平台组件来源、几何或输入模式变化，需要完整同步描述。
    DirtyPlatform = 1U << 2U,
    // 只有 Web 页内偏移变化。视口、层级、文档来源或可见性变化仍需完整同步。
    DirtyWebScroll = 1U << 3U,
};

class ViewGroup;

// 根 View 由 Scene 持有，非根 View 由父 ViewGroup 以 unique_ptr 唯一持有。
// 布局、绘制、命中和事件回调均在 UI 线程顺序调用，绘制阶段不得修改业务状态。
class View {
public:
    explicit View(ViewId id);
    virtual ~View() = default;

    View(const View&) = delete;
    View& operator=(const View&) = delete;

    ViewId id() const { return id_; }
    // 返回布局父节点的借用指针；根节点为 nullptr，父节点销毁后随子树一起失效。
    ViewGroup* parent() const { return parent_; }
    // 可直接修改参数，但修改后必须显式 requestLayout()，setter 不会自动感知这里的写入。
    LayoutParams& layoutParams() { return layoutParams_; }
    const LayoutParams& layoutParams() const { return layoutParams_; }
    // 最近一次 layout 的绝对几何，同时服务 Canvas、命中和平台组件描述。
    const Rect& frame() const { return frame_; }
    const Size& measuredSize() const { return measuredSize_; }
    bool visible() const { return visible_; }
    bool interactive() const { return interactive_; }
    uint8_t dirtyFlags() const { return dirtyFlags_; }

    void setBackground(Color color);
    void setCornerRadius(float radius);
    void setVisible(bool visible);
    void setInteractive(bool interactive);
    // Scene 通常只在根节点设置监听；dirty 沿 parent_ 上传到根后触发一次帧请求。
    void setInvalidationListener(std::function<void()> listener);
    // Application 只在当前输入根上设置结构监听；回调在节点移除或重排前同步执行。
    void setStructureListener(std::function<void()> listener);
    // Application 在绑定根节点时注入，ViewGroup 同步到现有及后续插入的子树。
    virtual void setTextMeasurer(TextMeasurer measurer);
    void requestLayout();
    void invalidate();

    // 父节点向下传约束并接收期望尺寸，再由 layout 写入最终绝对位置和大小。
    virtual Size measure(const Constraints& constraints);
    virtual void layout(const Rect& frame);
    // 只读取当前几何和状态并追加命令，不处理输入、导航或平台资源。
    virtual void draw(Canvas& canvas) const;
    // 在主 Canvas 和平台组件之后追加节点 Overlay；ViewGroup 会同时应用祖先裁剪。
    virtual void drawOverlay(Canvas&) const {}
    // Scene 在布局前统一推进节点动画；ViewGroup 先推进自身再按子节点顺序递归。
    virtual void advanceFrame(double) {}
    // 返回自身或后代是否有待推进动画，供 Scene 合并帧需求。
    virtual bool needsFrame() const { return false; }
    // 页面暂停时结束运动和手势但保留语义偏移；ViewGroup 递归到全部后代。
    virtual void cancelMotion() {}
    // point 与 frame 使用同一坐标系；返回本次 Down 的接收者，不建立输入会话。
    virtual View* hitTest(Point point);
    virtual bool acceptsInput() const { return false; }
    // Down 返回 false 表示拒绝整段手势；接受后同一目标收到后续事件。
    virtual bool onPointerEvent(const PointerEvent&) { return false; }
    // 返回借用指针，调用方不得保存到当前 ViewTree 销毁之后。
    virtual View* findView(ViewId id);
    // 按绘制顺序追加快照；被裁剪节点也保留，以区分暂时隐藏和真正移除。
    virtual void collectWebComponents(std::vector<WebComponentDescriptor>&, const Rect&) const {}
    // 一帧快照已生成后由 Application 递归清理，不应在绘制回调中提前调用。
    virtual void clearDirty();

protected:
    virtual void onDraw(Canvas&) const {}
    virtual Color backgroundForDraw() const { return background_; }
    void markDirty(uint8_t flags);
    void notifyStructureChanged();

    ViewGroup* parent_ = nullptr;
    LayoutParams layoutParams_;
    Rect frame_;
    Size measuredSize_;
    Color background_;
    float cornerRadius_ = 0.0F;
    bool visible_ = true;
    bool interactive_ = true;
    TextMeasurer textMeasurer_;

private:
    friend class ViewGroup;

    ViewId id_;
    uint8_t dirtyFlags_ = DirtyLayout | DirtyPaint;
    std::function<void()> invalidationListener_;
    std::function<void()> structureListener_;
};

// 子节点顺序同时决定布局遍历、绘制层级和 Web 合成顺序；命中测试按相反顺序执行。
class ViewGroup : public View {
public:
    explicit ViewGroup(ViewId id) : View(id) {}

    // 接管非空 child，返回借用引用；该子节点被移除或父节点销毁后失效。
    // 空指针抛出 std::invalid_argument；index 大于当前子节点数时抛出 std::out_of_range。
    View& addChild(std::unique_ptr<View> child);
    View& insertChild(size_t index, std::unique_ptr<View> child);
    // 只操作直接子节点。移除前取消当前根上的输入会话，返回被移除节点的所有权；不存在时返回 nullptr。
    std::unique_ptr<View> removeChild(ViewId id);
    // 将直接子节点移动到 [0, size) 的目标下标；不存在返回 false，越界抛出 std::out_of_range。
    bool moveChild(ViewId id, size_t index);
    const std::vector<std::unique_ptr<View>>& children() const { return children_; }

    void setTextMeasurer(TextMeasurer measurer) override;
    Size measure(const Constraints& constraints) override;
    void draw(Canvas& canvas) const override;
    void drawOverlay(Canvas& canvas) const override;
    void advanceFrame(double timeSeconds) override;
    bool needsFrame() const override;
    void cancelMotion() override;
    View* hitTest(Point point) override;
    // Down 通知只用于记录拦截上下文；Move 返回 true 后分发器把目标切换到本容器，
    // 先向原目标发送 Cancel，再补发本次 Down 和当前 Move。
    virtual bool onInterceptPointerEvent(const PointerEvent&) { return false; }
    View* findView(ViewId id) override;
    void collectWebComponents(std::vector<WebComponentDescriptor>& components,
                              const Rect& clip) const override;
    void clearDirty() override;

protected:
    std::vector<std::unique_ptr<View>> children_;
};

// 垂直线性布局：先测量普通子节点，再将剩余高度按 weight 分配；margin 和 spacing 只计算一次。
class Column : public ViewGroup {
public:
    explicit Column(ViewId id) : ViewGroup(id) {}
    void setPadding(Insets padding);
    void setSpacing(float spacing);

    Size measure(const Constraints& constraints) override;
    void layout(const Rect& frame) override;

private:
    Insets padding_;
    float spacing_ = 0.0F;
};

// 水平线性布局：先测量普通子节点，再将剩余宽度按 weight 分配；margin 和 spacing 只计算一次。
class Row : public ViewGroup {
public:
    explicit Row(ViewId id) : ViewGroup(id) {}
    void setPadding(Insets padding);
    void setSpacing(float spacing);

    Size measure(const Constraints& constraints) override;
    void layout(const Rect& frame) override;

private:
    Insets padding_;
    float spacing_ = 0.0F;
};

// 层叠布局：子节点默认居中，MatchParent 填满扣除 margin 后的区域；后添加者位于上层。
class Stack : public ViewGroup {
public:
    explicit Stack(ViewId id) : ViewGroup(id) {}
    Size measure(const Constraints& constraints) override;
    void layout(const Rect& frame) override;
};

// 单行文本：优先使用 AppConfig 注入的平台实际宽度，未注入或测量失败时用确定性近似值降级。
// 平台后端负责实际字体、基线和裁剪；core 不提供换行或富文本排版。
class TextView : public View {
public:
    TextView(ViewId id, std::string text, float textSize);

    void setText(std::string text);
    void setTextColor(Color color);
    void setTextSize(float size);
    void setTextAlign(TextAlign align);
    void setBold(bool bold);
    const std::string& text() const { return text_; }

    Size measure(const Constraints& constraints) override;

protected:
    void onDraw(Canvas& canvas) const override;

    std::string text_;
    Color textColor_ = Color::rgba(28, 32, 40);
    float textSize_;
    TextAlign align_ = TextAlign::Left;
    bool bold_ = false;
};

class Button : public TextView {
public:
    Button(ViewId id, std::string text, float textSize);

    // 有效 Up 时在 UI 线程调用一次；回调可提交导航，由 Application 在输入分发后统一提交。
    void setOnClick(std::function<void()> onClick);
    void setEnabled(bool enabled);
    bool acceptsInput() const override { return enabled_; }
    bool onPointerEvent(const PointerEvent& event) override;
    bool pressed() const { return pressed_; }

protected:
    Color backgroundForDraw() const override;

private:
    void setPressed(bool pressed);

    std::function<void()> onClick_;
    bool enabled_ = true;
    bool pressed_ = false;
};

// 用回调生成自定义自绘内容；回调在 UI 线程绘制阶段执行，只能读取状态并追加命令。
class RenderView : public View {
public:
    using Renderer = std::function<void(Canvas&, const Rect&)>;
    RenderView(ViewId id, Renderer renderer) : View(id), renderer_(std::move(renderer)) {}

protected:
    void onDraw(Canvas& canvas) const override;

private:
    Renderer renderer_;
};

} // namespace svk
