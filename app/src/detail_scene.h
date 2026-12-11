#pragma once

#include "svk/scene.h"

namespace svkapp {

class DetailScene final : public svk::Scene {
public:
    explicit DetailScene(float density);

    svk::View& root() override { return root_; }

private:
    svk::Column root_;
};

} // namespace svkapp
