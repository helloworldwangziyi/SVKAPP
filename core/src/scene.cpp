#include "svk/scene.h"

#include <stdexcept>
#include <utility>

namespace svk {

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

void Navigator::requestPop() {
    if (routes_.size() <= 1) return;
    pendingScene_.reset();
    pending_ = Pending::Pop;
    runtime_.requestFrame();
}

bool Navigator::applyPending() {
    if (pending_ == Pending::None) return false;
    // 先取出意图再执行生命周期，避免回调中的新导航意图被本次提交误清除。
    const Pending action = pending_;
    pending_ = Pending::None;

    if (action == Pending::Push) {
        auto scene = std::move(pendingScene_);
        pendingScene_.reset();
        if (scene == nullptr) return false;
        if (!routes_.empty()) routes_.back()->scene->onPause();
        scene->attachRuntime(&runtime_);
        auto route = std::make_unique<Route>();
        route->id = nextRouteId_++;
        route->scene = std::move(scene);
        route->scene->onStart();
        routes_.push_back(std::move(route));
        routes_.back()->scene->onResume();
        return true;
    }

    if (routes_.size() <= 1) return false;
    routes_.back()->scene->onPause();
    routes_.back()->scene->onStop();
    routes_.pop_back();
    routes_.back()->scene->onResume();
    return true;
}

Scene* Navigator::current() const {
    return routes_.empty() ? nullptr : routes_.back()->scene.get();
}

RouteId Navigator::currentRouteId() const {
    return routes_.empty() ? 0 : routes_.back()->id;
}

} // namespace svk
