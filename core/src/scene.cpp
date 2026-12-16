#include "svk/scene.h"

#include "svk/drawer.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace svk {

Scene::~Scene() = default;

void Scene::pause() {
    onPause();
    root().cancelMotion();
    if (drawer_ != nullptr) drawer_->cancelMotion();
}

void Scene::advanceFrame(double timeSeconds) {
    onFrame(timeSeconds);
    root().advanceFrame(timeSeconds);
    if (drawer_ != nullptr) drawer_->advance(timeSeconds);
}

void Scene::renderOverlay(Canvas& canvas) const {
    root().drawOverlay(canvas);
    drawOverlay(canvas);
    if (drawer_ != nullptr) drawer_->drawOverlay(canvas);
}

void Scene::clearOverlayDirty() {
    if (drawer_ != nullptr) drawer_->clearDirty();
}

bool Scene::needsAnyFrame() const {
    return needsFrame() || root().needsFrame() || (drawer_ != nullptr && drawer_->needsFrame());
}

void Scene::setDrawer(std::unique_ptr<DrawerView> drawer) {
    drawer_ = std::move(drawer);
    if (drawer_ != nullptr) {
        drawer_->setInvalidationListener([this] {
            // 页面可以读取 Overlay 进度参与布局，必须同时使根布局和绘制失效。
            root().requestLayout();
            root().invalidate();
        });
        invalidate();
    }
}

void Scene::layoutOverlay() {
    if (drawer_ != nullptr) drawer_->layoutOverlay(root().frame());
}

View* Scene::findView(ViewId id) {
    if (View* result = root().findView(id)) return result;
    return drawer_ == nullptr ? nullptr : drawer_->findView(id);
}

void Scene::attachRoot(View& root) {
    root.setInvalidationListener([this] { invalidate(); });
}

void Scene::invalidate() {
    if (runtime_ != nullptr) runtime_->requestFrame();
}

void Scene::attachRuntime(SceneRuntime* runtime) {
    runtime_ = runtime;
}

void Navigator::setInitial(std::unique_ptr<Scene> scene) {
    if (!routes_.empty() || scene == nullptr) throw std::invalid_argument("Invalid initial scene");
    scene->attachRuntime(&runtime_);
    auto route = std::make_unique<Route>();
    route->id = nextRouteId_++;
    route->scene = std::move(scene);
    route->scene->onStart();
    routes_.push_back(std::move(route));
    routes_.back()->scene->onResume();
    runtime_.requestFrame();
}

void Navigator::requestPush(std::unique_ptr<Scene> scene) {
    if (scene == nullptr) return;
    pendingScene_ = std::move(scene);
    pending_ = Pending::Push;
    runtime_.requestFrame();
}

void Navigator::requestReplace(std::unique_ptr<Scene> scene) {
    if (scene == nullptr || routes_.empty()) return;
    pendingScene_ = std::move(scene);
    pending_ = Pending::Replace;
    runtime_.requestFrame();
}

void Navigator::requestPop() {
    if (routes_.size() <= 1) return;
    pendingScene_.reset();
    pending_ = Pending::Pop;
    runtime_.requestFrame();
}

bool Navigator::applyPending(double timeSeconds) {
    if (pending_ == Pending::None) return false;
    if (transition_ != nullptr) finishTransition();
    if (pending_ == Pending::None) return false;
    // 先取出意图再执行生命周期，避免回调中的新导航意图被本次提交误清除。
    const Pending action = pending_;
    pending_ = Pending::None;

    if (action == Pending::Push) {
        auto scene = std::move(pendingScene_);
        if (scene == nullptr) return false;
        Route* outgoing = routes_.empty() ? nullptr : routes_.back().get();
        if (outgoing != nullptr) outgoing->scene->pause();
        scene->attachRuntime(&runtime_);
        auto route = std::make_unique<Route>();
        route->id = nextRouteId_++;
        route->scene = std::move(scene);
        route->scene->onStart();
        routes_.push_back(std::move(route));
        if (outgoing != nullptr) {
            transition_ = std::make_unique<Transition>();
            transition_->startTime = timeSeconds;
            transition_->prepareStartTime = timeSeconds;
            transition_->preparing = true;
            transition_->snapshot = TransitionSnapshot{
                TransitionKind::Push, outgoing->scene.get(), routes_.back()->scene.get(),
                outgoing->id, routes_.back()->id, nextTransitionGeneration_++, 0.0F};
        } else {
            routes_.back()->scene->onResume();
        }
        return true;
    }

    if (action == Pending::Replace) {
        if (routes_.empty()) return false;
        auto scene = std::move(pendingScene_);
        auto replaced = std::move(routes_.back());
        replaced->scene->pause();
        scene->attachRuntime(&runtime_);
        auto route = std::make_unique<Route>();
        route->id = nextRouteId_++;
        route->scene = std::move(scene);
        route->scene->onStart();
        routes_.back() = std::move(route);
        transition_ = std::make_unique<Transition>();
        transition_->startTime = timeSeconds;
        transition_->prepareStartTime = timeSeconds;
        transition_->preparing = true;
        transition_->snapshot = TransitionSnapshot{
            TransitionKind::Replace, replaced->scene.get(), routes_.back()->scene.get(),
            replaced->id, routes_.back()->id, nextTransitionGeneration_++, 0.0F};
        transition_->removed = std::move(replaced);
        return true;
    }

    if (routes_.size() <= 1) return false;
    routes_.back()->scene->pause();
    auto removed = std::move(routes_.back());
    routes_.pop_back();
    transition_ = std::make_unique<Transition>();
    transition_->startTime = timeSeconds;
    transition_->prepareStartTime = timeSeconds;
    transition_->preparing = true;
    transition_->snapshot = TransitionSnapshot{
        TransitionKind::Pop, removed->scene.get(), routes_.back()->scene.get(),
        removed->id, routes_.back()->id, nextTransitionGeneration_++, 0.0F};
    transition_->removed = std::move(removed);
    return true;
}

void Navigator::advanceTransition(double timeSeconds) {
    if (transition_ == nullptr) return;
    if (!std::isfinite(timeSeconds) || !std::isfinite(transition_->startTime)) {
        finishTransition();
        return;
    }
    if (transition_->preparing) {
        if (!transition_->incomingPrepared &&
            timeSeconds - transition_->prepareStartTime < kPrepareTimeoutSeconds) {
            return;
        }
        // 准备阶段不消耗动画时长；从确认后的下一帧开始完整播放。
        transition_->preparing = false;
        transition_->incomingPrepared = false;
        transition_->startTime = timeSeconds;
        return;
    }
    const double elapsed = std::max(0.0, timeSeconds - transition_->startTime);
    const float t = std::clamp(static_cast<float>(elapsed / kTransitionDurationSeconds), 0.0F, 1.0F);
    transition_->snapshot.progress = 1.0F - std::pow(1.0F - t, 3.0F);
    if (t >= 1.0F) finishTransition();
}

bool Navigator::armTransition(double timeSeconds) {
    if (transition_ == nullptr || !transition_->preparing) return false;
    transition_->preparing = false;
    transition_->incomingPrepared = false;
    transition_->startTime = timeSeconds;
    return true;
}

bool Navigator::notifyIncomingPrepared(RouteId routeId) {
    if (transition_ == nullptr || !transition_->preparing ||
        transition_->snapshot.incomingRoute != routeId) {
        return false;
    }
    transition_->incomingPrepared = true;
    return true;
}

void Navigator::finishTransition() {
    if (transition_ == nullptr) return;
    auto completed = std::move(transition_);
    transition_.reset();
    completed->snapshot.progress = 1.0F;
    if (completed->snapshot.kind == TransitionKind::Push) {
        completed->snapshot.incoming->onResume();
        return;
    }
    // Pop 与 Replace 都在视觉终点关闭并释放离场 Route。
    completed->snapshot.outgoing->onStop();
    completed->removed.reset();
    completed->snapshot.incoming->onResume();
}

std::optional<TransitionSnapshot> Navigator::transitionSnapshot() const {
    if (transition_ == nullptr) return std::nullopt;
    return transition_->snapshot;
}

View* Navigator::findView(RouteId routeId, ViewId viewId) {
    for (const auto& route : routes_) {
        if (route->id == routeId) return route->scene->findView(viewId);
    }
    if (transition_ != nullptr && transition_->removed != nullptr && transition_->removed->id == routeId) {
        return transition_->removed->scene->findView(viewId);
    }
    return nullptr;
}

Scene* Navigator::current() const {
    return routes_.empty() ? nullptr : routes_.back()->scene.get();
}

RouteId Navigator::currentRouteId() const {
    return routes_.empty() ? 0 : routes_.back()->id;
}

} // namespace svk
