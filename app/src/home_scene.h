#pragma once

#include "svk/scene.h"

namespace svkapp {

// A 首页使用 Column 表达纵向内容流，底部 Spacer 将页脚推到剩余空间末端。
// root_ 由 Scene 持有；status_ 是其子树的借用指针，仅在当前 Scene 存活期间用于更新本地计数。
class HomeScene final : public svk::Scene {
public:
    explicit HomeScene(float density);

    svk::View& root() override { return root_; }

private:
    svk::Column root_;
    svk::TextView* status_ = nullptr;
    float density_;
    int count_ = 0;
};

} // namespace svkapp
