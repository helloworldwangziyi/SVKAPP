#pragma once

#include "svk/scene.h"

namespace svkapp {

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
