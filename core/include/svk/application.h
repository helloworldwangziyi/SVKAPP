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
    // UI 线程每帧调用，返回是否还需调度下一帧。两个 Canvas 由调用方持有，同帧提交。
    // 保留上一帧主 Canvas 的宿主可传入 webScrollOnly。输出 true 时复用主画面，
    // 只需提交 Web 偏移和最新 Overlay。首次绘制、换页或布局变化时输出 false。
    bool render(Canvas& canvas, double timeSeconds, Canvas* overlayCanvas = nullptr,
                bool* webScrollOnly = nullptr);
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
    // UI 线程按原始时间顺序提交联动 Web 的单指事件。未激活时交由 Web 处理。
    GestureOwner dispatchWebPointer(const PointerEvent& event, WebHit hit);
    // 平台在 UI 线程回报当前 Route 内 Web 的真实物理像素高度；节点不存在时返回 false。
    bool setWebDocumentHeight(ViewId id, float height);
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
    RouteId renderedRoute_ = 0;
    bool viewportDirty_ = true;
    bool paused_ = false;
};

} // namespace svk
