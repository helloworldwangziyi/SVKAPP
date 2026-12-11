#pragma once

#include "svk/scene.h"

#include <memory>

namespace svkapp {

class LinkedView;

class LinkedScene final : public svk::Scene {
public:
    explicit LinkedScene(float density);
    ~LinkedScene() override;

    svk::View& root() override;
    void onPause() override;
    void onFrame(double timeSeconds) override;
    void drawOverlay(svk::Canvas& canvas) const override;
    bool needsFrame() const override;
    bool handleBack() override;

    int selectedPage() const;
    float pageProgress() const;
    float outerOffset() const;
    float drawerProgress() const;

private:
    std::unique_ptr<LinkedView> view_;
};

} // namespace svkapp
