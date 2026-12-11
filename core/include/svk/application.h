#pragma once

#include "svk/input.h"
#include "svk/scene.h"

#include <functional>

namespace svk {

struct AppConfig {
    float density = 1.0F;
    std::function<void()> requestFrame;
};

// Application 是公共 C++ 入口返回的唯一应用对象；平台不得另建首页或 Route 栈。
class Application final : public SceneRuntime {
public:
    explicit Application(AppConfig config);
    ~Application() override;

    void setInitialScene(std::unique_ptr<Scene> scene);
    void setViewport(float width, float height, Insets safeInsets);
    bool dispatchPointer(const PointerEvent& event);
    bool handleBack();
    // Canvas 由调用方持有且仅本次调用写入；overlayCanvas 与主 Canvas 必须以同一帧提交。
    bool render(Canvas& canvas, double timeSeconds, Canvas* overlayCanvas = nullptr);
    void onPause();
    void onResume();

    void requestFrame() override;
    void pushScene(std::unique_ptr<Scene> scene) override;
    void popScene() override;

    Scene* activeScene() const { return navigator_.current(); }
    size_t routeCount() const { return navigator_.size(); }
    RouteId currentRouteId() const { return navigator_.currentRouteId(); }
    float density() const { return config_.density; }
    const Rect& safeFrame() const { return safeFrame_; }
    View* findView(ViewId id) const;
    // 最近一帧的 Web 节点快照，包含暂时被裁剪的节点，按 ViewTree 绘制顺序排列。
    const std::vector<WebComponentDescriptor>& webComponents() const { return webComponents_; }

private:
    void flushNavigation();
    void syncInputRoot();

    AppConfig config_;
    Navigator navigator_;
    InputDispatcher input_;
    float viewportWidth_ = 0.0F;
    float viewportHeight_ = 0.0F;
    Insets safeInsets_;
    Rect safeFrame_;
    std::vector<WebComponentDescriptor> webComponents_;
    bool viewportDirty_ = true;
    bool paused_ = false;
};

} // namespace svk
