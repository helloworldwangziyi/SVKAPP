#pragma once

#include "svk/scene.h"

#include <memory>

namespace svkapp {

class DualWebView;

// D 页独占根 View 和两个 Web 节点；创建、布局、输入和析构均在 UI 线程执行。
class DualWebScene final : public svk::Scene {
public:
    explicit DualWebScene(float density);
    ~DualWebScene() override;

    // 返回 Scene 持有的根 View，生命周期与当前 Scene 一致。
    svk::View& root() override;

private:
    std::unique_ptr<DualWebView> view_;
};

} // namespace svkapp
