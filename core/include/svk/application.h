#pragma once

#include "svk/input.h"
#include "svk/scene.h"

#include <functional>

namespace svk {

struct AppConfig {
    // 逻辑像素到物理像素的比例，主要用于手势阈值；布局尺寸仍全部由物理像素表达。
    float density = 1.0F;
    // 平台在 UI 线程同步测量单行文本，参数为文本、物理像素字号和是否粗体。
    TextMeasurer measureText;
    // 在 UI 线程调用。实现应合并请求并安排后续帧，不同步重入 render()。
    std::function<void()> requestFrame;
};

// Application 是公共 C++ 入口返回的唯一应用对象；平台不得另建首页或 Route 栈。
// Application、Scene、ViewTree 和平台宿主均在同一 UI 线程顺序访问，内部不加锁。
class Application final : public SceneRuntime {
public:
    explicit Application(AppConfig config);
    ~Application() override;

    // 只能在空栈时调用一次，接管非空 Scene；违反约定时抛出 std::invalid_argument。
    void setInitialScene(std::unique_ptr<Scene> scene);
    // width/height 是宿主完整尺寸，safeInsets 只在这里转换一次；相同输入不会重复请求帧。
    void setViewport(float width, float height, Insets safeInsets);
    // 按原始时间顺序提交固定宿主坐标的事件。暂停或无 Scene 时返回 false；转场中拦截页面输入并返回 true。
    bool dispatchPointer(const PointerEvent& event);
    // 活跃转场先落定，再给目标 Scene 处理并尝试 pop；栈底未消费时返回 false，由平台执行默认返回行为。
    bool handleBack();
    // UI 线程每帧调用，依次提交导航、推进转场和页内动画、布局、生成双 Scene 主画面/Overlay 和 Web 快照。
    // timeSeconds 与输入共用宿主时钟；返回 true 表示转场、动画或惯性仍需下一帧。
    // Canvas 由调用方持有，内容保留到下一次完整重绘。overlayCanvas 每帧清空重建。
    // webScrollOnly 输出 true 时可复用主 Canvas，只同步 Web 偏移和最新 Overlay；
    // 首次绘制、换页、布局或其他 dirty 会输出 false，调用方必须重新执行主 Canvas。
    bool render(Canvas& canvas, double timeSeconds, Canvas* overlayCanvas = nullptr,
                bool* webScrollOnly = nullptr);
    // 幂等生命周期入口。暂停先取消输入，恢复后强制完整布局并请求一帧。
    void onPause();
    void onResume();

    void requestFrame() override;
    void pushScene(std::unique_ptr<Scene> scene) override;
    void replaceScene(std::unique_ptr<Scene> scene) override;
    void popScene() override;

    // 以下指针和引用均为借用，当前 Route 或对应 View 销毁后失效。
    Scene* activeScene() const { return navigator_.current(); }
    size_t routeCount() const { return navigator_.size(); }
    RouteId currentRouteId() const { return navigator_.currentRouteId(); }
    bool transitioning() const { return navigator_.transitioning(); }
    // 为 true 时新入场 Route 正在等待平台创建/预加载组件，动画进度保持 0 且输入仍被拦截。
    bool transitionPreparing() const { return navigator_.transitionPreparing(); }
    float transitionProgress() const { return navigator_.transitionProgress(); }
    float density() const { return config_.density; }
    const Rect& safeFrame() const { return safeFrame_; }
    View* findView(ViewId id) const;
    View* findView(RouteId routeId, ViewId id);
    // UI 线程按原始时间顺序提交联动 Web 的单指事件。未激活时交由 Web 处理。
    GestureOwner dispatchWebPointer(const PointerEvent& event, WebHit hit);
    // 平台回报指定 Route 内 Web 的真实物理像素高度；节点不存在或高度非有限值时返回 false。
    // 两参数版本使用当前 Route；转场期间平台必须传入描述中的 RouteId，拒绝迟到回调写错页面。
    bool setWebDocumentHeight(ViewId id, float height);
    bool setWebDocumentHeight(RouteId routeId, ViewId id, float height);
    // 最近一帧的 Web 节点快照，包含暂时被裁剪的节点，按 ViewTree 绘制顺序排列。
    // 返回借用引用，下一次 render() 重建快照后不得继续保存其中的引用。
    const std::vector<WebComponentDescriptor>& webComponents() const { return webComponents_; }
    // 平台已为入场 Route 创建完成预加载组件；仅转场准备阶段接受，并请求下一帧。
    bool notifyPlatformPrepared(RouteId routeId);

private:
    void flushNavigation(double timeSeconds);
    void syncInputRoot();
    void layoutScene(Scene& scene);
    void appendSceneFrame(Scene& scene, RouteId routeId, float translationX,
                          Canvas& canvas, Canvas* overlayCanvas, bool transitioning, bool drawMain);
    void appendPreparingIncoming(Scene& scene, RouteId routeId);
    void appendRetainedWebComponents(const std::vector<RouteId>& activeRoutes);

    AppConfig config_;
    Navigator navigator_;
    InputDispatcher input_;
    View* structureRoot_ = nullptr;
    float viewportWidth_ = 0.0F;
    float viewportHeight_ = 0.0F;
    Insets safeInsets_;
    Rect safeFrame_;
    std::vector<WebComponentDescriptor> webComponents_;
    RouteId renderedRoute_ = 0;
    double clockSeconds_ = 0.0;
    bool renderedTransition_ = false;
    bool viewportDirty_ = true;
    bool paused_ = false;
};

} // namespace svk
