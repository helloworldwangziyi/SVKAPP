#pragma once

#include "svk/view.h"

#include <cstdint>
#include <memory>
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
    virtual void popScene() = 0;
};

// 一个 Scene 是一个完整逻辑界面，拥有根 View 和页面状态，不拥有平台系统组件。
class Scene {
public:
    explicit Scene(std::string name) : name_(std::move(name)) {}
    virtual ~Scene() = default;

    // 返回 Scene 持有的根节点，引用在 Scene 析构后失效。
    virtual View& root() = 0;
    // 首次入栈时调用 onStart；成为可交互页时调用 onResume。
    virtual void onStart() {}
    virtual void onResume() {}
    // 被新页覆盖、pop 或应用暂停时调用 onPause；pop 销毁前还会调用 onStop。
    virtual void onPause() {}
    virtual void onStop() {}
    // 仅当前页在布局和绘制前推进动画；可以标 dirty 或提交导航，但不能直接绘制平台资源。
    virtual void onFrame(double) {}
    // 与 root 同帧在 UI 线程调用，只生成平台组件上方的透明 Overlay，不直接操作平台资源。
    virtual void drawOverlay(Canvas&) const {}
    // 动画或惯性尚未结束时返回 true；Application 据此请求连续帧。
    virtual bool needsFrame() const { return false; }
    // 返回 true 表示页面内部状态已消费返回，例如先关闭抽屉。
    virtual bool handleBack() { return false; }

    const std::string& name() const { return name_; }
    SceneRuntime* runtime() const { return runtime_; }

    // 仅在 Scene 已绑定 runtime 后由 UI 线程调用；结果由 Navigator 在导航边界统一提交。
    template<typename T, typename... Args>
    void navigateTo(Args&&... args) {
        runtime()->pushScene(std::make_unique<T>(std::forward<Args>(args)...));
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
    // 非拥有指针，由 Navigator 在入栈前绑定。
    SceneRuntime* runtime_ = nullptr;
};

using RouteId = uint64_t;

struct Route {
    // 在 Navigator 内单调分配，仅表达导航身份，不复用 ViewId 或平台宿主身份。
    RouteId id = 0;
    std::unique_ptr<Scene> scene;
};

// Navigator 持有逻辑 Route 栈；平台宿主只读取当前 Scene，不拥有另一份导航结果。
// 所有接口只在 UI 线程调用，栈顶是唯一接收输入、执行帧回调的 Scene。
class Navigator {
public:
    explicit Navigator(SceneRuntime& runtime) : runtime_(runtime) {}

    // 空栈且 scene 非空时成功，否则抛出 std::invalid_argument。
    void setInitial(std::unique_ptr<Scene> scene);
    // 空 scene 被忽略。待提交意图只有一个槽位，新意图覆盖旧意图，避免连续点击无界积压。
    void requestPush(std::unique_ptr<Scene> scene);
    void requestPop();
    // 在输入或帧边界提交当前意图；返回是否实际改变了 Route 栈。
    bool applyPending();

    Scene* current() const;
    size_t size() const { return routes_.size(); }
    RouteId currentRouteId() const;
    bool hasPending() const { return pending_ != Pending::None; }

private:
    enum class Pending { None, Push, Pop };

    SceneRuntime& runtime_;
    std::vector<std::unique_ptr<Route>> routes_;
    std::unique_ptr<Scene> pendingScene_;
    Pending pending_ = Pending::None;
    RouteId nextRouteId_ = 1;
};

} // namespace svk
