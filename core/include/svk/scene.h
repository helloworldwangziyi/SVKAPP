#pragma once

#include "svk/drawer.h"
#include "svk/view.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace svk {

class Scene;

// SceneRuntime 由 Application 实现且必须比 Scene 存活更久；Scene 只提交意图，
// 不在按钮或输入回调内直接切换栈、销毁当前输入目标。
class SceneRuntime {
public:
    virtual ~SceneRuntime() = default;
    virtual void requestFrame() = 0;
    // 接管 Scene 所有权，实际导航延迟到 Navigator 的提交边界。
    virtual void pushScene(std::unique_ptr<Scene> scene) = 0;
    virtual void replaceScene(std::unique_ptr<Scene> scene) = 0;
    virtual void popScene() = 0;
};

// 一个 Scene 是一个完整逻辑界面，拥有根 View 和页面状态，不拥有平台系统组件。
class Scene {
public:
    explicit Scene(std::string name) : name_(std::move(name)) {}
    virtual ~Scene();

    // 返回 Scene 持有的根节点，引用在 Scene 析构后失效。
    virtual View& root() = 0;
    const View& root() const { return const_cast<Scene*>(this)->root(); }
    // 首次入栈时调用 onStart；初始进入或入场转场完成、恢复可交互时调用 onResume。
    virtual void onStart() {}
    virtual void onResume() {}
    // 新页入场或 pop 转场开始、应用暂停时调用 onPause；pop 转场结束销毁前调用 onStop。
    virtual void onPause() {}
    virtual void onStop() {}
    // 仅当前页在布局和绘制前推进动画；可以标 dirty 或提交导航，但不能直接绘制平台资源。
    virtual void onFrame(double) {}
    // 与 root 同帧在 UI 线程调用，只生成页面专属 Overlay，不直接操作平台资源。
    virtual void drawOverlay(Canvas&) const {}
    // 页面自有动画或惯性尚未结束时返回 true，不包含通用 Overlay。
    virtual bool needsFrame() const { return false; }
    // 返回 true 表示页面专属状态已消费返回；通用 Overlay 由 Application 优先处理。
    virtual bool handleBack() { return false; }

    const std::string& name() const { return name_; }
    SceneRuntime* runtime() const { return runtime_; }

    // App 只配置抽屉内容；core 接管其布局、输入、动画、返回和 Overlay 绘制。
    // 设置后由 Scene 唯一持有，App 不再保存所有权或驱动其生命周期。
    void setDrawer(std::unique_ptr<DrawerView> drawer);
    DrawerView* drawer() const { return drawer_.get(); }
    // 以下入口只由 Application/Navigator 调用，统一串起页面与通用 Overlay 的生命周期。
    void pause();
    void advanceFrame(double timeSeconds);
    void renderOverlay(Canvas& canvas) const;
    void clearOverlayDirty();
    bool needsAnyFrame() const;
    // Application 在 root 完成布局后调用，不能在 App 页面中手动调用。
    void layoutOverlay();
    // 查找根 ViewTree 和抽屉内的稳定 ViewId；返回借用指针，Scene 销毁后失效。
    View* findView(ViewId id);

    // 仅在 Scene 已绑定 runtime 后由 UI 线程调用；结果由 Navigator 在导航边界统一提交。
    template<typename T, typename... Args>
    void navigateTo(Args&&... args) {
        runtime()->pushScene(std::make_unique<T>(std::forward<Args>(args)...));
    }
    template<typename T, typename... Args>
    void navigateReplace(Args&&... args) {
        runtime()->replaceScene(std::make_unique<T>(std::forward<Args>(args)...));
    }
    void navigateBack() { runtime()->popScene(); }

protected:
    // 页面树构建后绑定根节点失效通知；root 必须由 Scene 持有并存活到 Scene 析构。
    void attachRoot(View& root);
    void invalidate();

private:
    friend class Navigator;
    void attachRuntime(SceneRuntime* runtime);

    std::string name_;
    std::unique_ptr<DrawerView> drawer_;
    // 非拥有指针，由 Navigator 在入栈前绑定。
    SceneRuntime* runtime_ = nullptr;
};

using RouteId = uint64_t;

struct Route {
    // 在 Navigator 内单调分配，仅表达导航身份，不复用 ViewId 或平台宿主身份。
    RouteId id = 0;
    std::unique_ptr<Scene> scene;
};

enum class TransitionKind { Push, Pop, Replace };

// 快照中的 Scene 指针仅在当前 UI 调用内借用；推进、完成或开始下一次导航后失效。
struct TransitionSnapshot {
    TransitionKind kind = TransitionKind::Push;
    Scene* outgoing = nullptr;
    Scene* incoming = nullptr;
    RouteId outgoingRoute = 0;
    RouteId incomingRoute = 0;
    uint64_t generation = 0;
    // 已应用 easeOutCubic 的 [0,1] 视觉进度；所有页面与系统组件共用该值。
    float progress = 0.0F;
};

// Navigator 持有逻辑 Route 栈；平台宿主只读取当前 Scene，不拥有另一份导航结果。
// 所有接口只在 UI 线程调用。转场中由 Application 统一拦截输入，目标栈顶是唯一执行帧回调的 Scene。
class Navigator {
public:
    explicit Navigator(SceneRuntime& runtime) : runtime_(runtime) {}

    // 空栈且 scene 非空时成功，否则抛出 std::invalid_argument。
    void setInitial(std::unique_ptr<Scene> scene);
    // 空 scene 被忽略。待提交意图只有一个槽位，新意图覆盖旧意图，避免连续点击无界积压。
    void requestPush(std::unique_ptr<Scene> scene);
    // 用新 Route 替换栈顶，栈深度不变；空栈或空 scene 忽略。转场结束后销毁被替换 Scene。
    void requestReplace(std::unique_ptr<Scene> scene);
    void requestPop();
    // 在输入或帧边界以宿主时钟开始转场并确定逻辑 Route；返回逻辑栈是否变化。
    bool applyPending(double timeSeconds);
    // 转场使用同一个宿主时钟。到达终点、前后台或中断时都通过同一路径完成生命周期。
    void advanceTransition(double timeSeconds);
    void finishTransition();

    Scene* current() const;
    size_t size() const { return routes_.size(); }
    RouteId currentRouteId() const;
    bool hasPending() const { return pending_ != Pending::None; }
    bool transitioning() const { return transition_ != nullptr; }
    // 为 true 时入场 Route 正在等待平台预加载，进度保持 0 且页面输入继续被拦截。
    bool transitionPreparing() const { return transition_ != nullptr && transition_->preparing; }
    // 无活跃转场时进度为 0，快照为 nullopt；返回快照按值复制其中的借用指针。
    float transitionProgress() const { return transition_ == nullptr ? 0.0F : transition_->snapshot.progress; }
    std::optional<TransitionSnapshot> transitionSnapshot() const;
    // 不等待平台准备的转场直接开始动画；已开始或已完成的转场返回 false。
    bool armTransition(double timeSeconds);
    // 宿主确认入场平台组件已创建并开始加载；仅接受当前准备中的入场 Route。
    bool notifyIncomingPrepared(RouteId routeId);
    // 可查找转场保留的离场 Route；Route 或 View 不存在时返回 nullptr。
    View* findView(RouteId routeId, ViewId viewId);
    // 返回导航栈内 Route 的借用列表；仅在 UI 线程、两次导航提交之间有效。
    const std::vector<std::unique_ptr<Route>>& routeStack() const { return routes_; }

private:
    enum class Pending { None, Push, Pop, Replace };

    struct Transition {
        TransitionSnapshot snapshot;
        double startTime = 0.0;
        double prepareStartTime = 0.0;
        // 入场 Route 含目标位置可见的平台组件时必须等待宿主创建完成或超时跳过。
        bool preparing = false;
        bool incomingPrepared = false;
        // Pop/Replace 的离场 Route 由 removed 持有到转场结束；Push 的离场 Route 仍在 routes_ 中。
        std::unique_ptr<Route> removed;
    };

    static constexpr double kTransitionDurationSeconds = 0.24;
    static constexpr double kPrepareTimeoutSeconds = 0.30;

    SceneRuntime& runtime_;
    std::vector<std::unique_ptr<Route>> routes_;
    std::unique_ptr<Scene> pendingScene_;
    Pending pending_ = Pending::None;
    std::unique_ptr<Transition> transition_;
    uint64_t nextTransitionGeneration_ = 1;
    RouteId nextRouteId_ = 1;
};

} // namespace svk
