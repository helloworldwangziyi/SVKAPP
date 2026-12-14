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

using ViewId = uint64_t;

enum DirtyFlags : uint8_t {
    DirtyNone = 0,
    DirtyLayout = 1U << 0U,
    DirtyPaint = 1U << 1U,
    DirtyPlatform = 1U << 2U,
    // 只有 Web 页内偏移变化。视口、层级、文档来源或可见性变化仍需完整同步。
    DirtyWebScroll = 1U << 3U,
};

class ViewGroup;

// View 由 ViewTree 唯一持有；布局、绘制和命中均在 UI 线程顺序调用。
class View {
public:
    explicit View(ViewId id);
    virtual ~View() = default;

    View(const View&) = delete;
    View& operator=(const View&) = delete;

    ViewId id() const { return id_; }
    LayoutParams& layoutParams() { return layoutParams_; }
    const LayoutParams& layoutParams() const { return layoutParams_; }
    const Rect& frame() const { return frame_; }
    const Size& measuredSize() const { return measuredSize_; }
    bool visible() const { return visible_; }
    bool interactive() const { return interactive_; }
    uint8_t dirtyFlags() const { return dirtyFlags_; }

    void setBackground(Color color);
    void setCornerRadius(float radius);
    void setVisible(bool visible);
    void setInteractive(bool interactive);
    void setInvalidationListener(std::function<void()> listener);
    void requestLayout();
    void invalidate();

    virtual Size measure(const Constraints& constraints);
    virtual void layout(const Rect& frame);
    virtual void draw(Canvas& canvas) const;
    virtual View* hitTest(Point point);
    virtual bool acceptsInput() const { return false; }
    virtual bool onPointerEvent(const PointerEvent&) { return false; }
    virtual View* findView(ViewId id);
    virtual void collectWebComponents(std::vector<WebComponentDescriptor>&, const Rect&) const {}
    virtual void clearDirty();

protected:
    virtual void onDraw(Canvas&) const {}
    virtual Color backgroundForDraw() const { return background_; }
    void markDirty(uint8_t flags);

    ViewGroup* parent_ = nullptr;
    LayoutParams layoutParams_;
    Rect frame_;
    Size measuredSize_;
    Color background_;
    float cornerRadius_ = 0.0F;
    bool visible_ = true;
    bool interactive_ = true;

private:
    friend class ViewGroup;

    ViewId id_;
    uint8_t dirtyFlags_ = DirtyLayout | DirtyPaint;
    std::function<void()> invalidationListener_;
};

class ViewGroup : public View {
public:
    explicit ViewGroup(ViewId id) : View(id) {}

    View& addChild(std::unique_ptr<View> child);
    const std::vector<std::unique_ptr<View>>& children() const { return children_; }

    Size measure(const Constraints& constraints) override;
    void draw(Canvas& canvas) const override;
    View* hitTest(Point point) override;
    View* findView(ViewId id) override;
    void collectWebComponents(std::vector<WebComponentDescriptor>& components,
                              const Rect& clip) const override;
    void clearDirty() override;

protected:
    std::vector<std::unique_ptr<View>> children_;
};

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

class Stack : public ViewGroup {
public:
    explicit Stack(ViewId id) : ViewGroup(id) {}
    Size measure(const Constraints& constraints) override;
    void layout(const Rect& frame) override;
};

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
