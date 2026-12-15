#pragma once

#include "svk/scene.h"

namespace svk {
class WebView;
}

namespace svkapp {

// D 页通过共享顶栏、Column 和 Row 组合两个 Web 节点；所有对象均在 UI 线程使用。
class DualWebScene final : public svk::Scene {
public:
    explicit DualWebScene(float density);
    ~DualWebScene() override;

    // 返回 Scene 持有的根 View，生命周期与当前 Scene 一致。
    svk::View& root() override;

private:
    svk::Column root_;
    svk::WebView* leftWeb_ = nullptr;
    svk::WebView* rightWeb_ = nullptr;
};

} // namespace svkapp
