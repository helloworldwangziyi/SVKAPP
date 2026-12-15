#pragma once

#include "svk/view.h"

#include <functional>
#include <string>

namespace svkapp::demo {

// App 共享顶栏由父 ViewGroup 唯一持有；布局、输入和回调均在 UI 线程执行。
// separatorThickness 小于等于 0 时使用 density；actionButton() 返回借用指针，
// 顶栏被移除或销毁后失效，未配置动作按钮时返回 nullptr。
class AppTopBar final : public svk::ViewGroup {
public:
    AppTopBar(svk::ViewId id, float density, svk::ViewId titleId, std::string title,
              svk::ViewId backId, std::string backText, std::function<void()> onBack,
              svk::ViewId actionId = 0, std::string actionText = {},
              std::function<void()> onAction = {}, float separatorThickness = 0.0F);

    void layout(const svk::Rect& frame) override;
    svk::Button* actionButton() const { return action_; }

protected:
    void onDraw(svk::Canvas& canvas) const override;

private:
    float density_;
    float separatorThickness_;
    svk::TextView* title_ = nullptr;
    svk::Button* back_ = nullptr;
    svk::Button* action_ = nullptr;
};

} // namespace svkapp::demo
