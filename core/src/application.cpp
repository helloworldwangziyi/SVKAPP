#include "svk/application.h"

#include "svk/drawer.h"
#include "svk/web_view.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace svk {

Application::Application(AppConfig config)
    : config_(std::move(config)), navigator_(*this), input_(config_.density) {}

Application::~Application() {
    if (structureRoot_ != nullptr) {
        structureRoot_->setStructureListener(nullptr);
        structureRoot_ = nullptr;
    }
    input_.cancel();
}

void Application::setInitialScene(std::unique_ptr<Scene> scene) {
    navigator_.setInitial(std::move(scene));
    syncInputRoot();
}

void Application::setViewport(float width, float height, Insets safeInsets) {
    if (viewportWidth_ == width && viewportHeight_ == height &&
        safeInsets_.left == safeInsets.left && safeInsets_.top == safeInsets.top &&
        safeInsets_.right == safeInsets.right && safeInsets_.bottom == safeInsets.bottom) {
        return;
    }
    viewportWidth_ = std::max(0.0F, width);
    viewportHeight_ = std::max(0.0F, height);
    safeInsets_ = safeInsets;
    safeFrame_ = Rect{
        safeInsets.left,
        safeInsets.top,
        std::max(0.0F, viewportWidth_ - safeInsets.horizontal()),
        std::max(0.0F, viewportHeight_ - safeInsets.vertical()),
    };
    viewportDirty_ = true;
    requestFrame();
}

bool Application::dispatchPointer(const PointerEvent& event) {
    if (paused_ || navigator_.current() == nullptr) return false;
    clockSeconds_ = event.timeSeconds;
    navigator_.advanceTransition(clockSeconds_);
    flushNavigation(clockSeconds_);
    if (navigator_.transitioning()) {
        input_.cancel();
        return true;
    }
    syncInputRoot();
    const bool handled = input_.dispatch(event);
    flushNavigation(clockSeconds_);
    syncInputRoot();
    return handled;
}

bool Application::handleBack() {
    if (paused_ || navigator_.current() == nullptr) return false;
    input_.cancel();
    flushNavigation(clockSeconds_);
    navigator_.finishTransition();
    Scene* scene = navigator_.current();
    if (scene->drawer() != nullptr && scene->drawer()->handleBack()) return true;
    if (scene->handleBack()) return true;
    if (navigator_.size() <= 1) return false;
    navigator_.requestPop();
    flushNavigation(clockSeconds_);
    syncInputRoot();
    return true;
}

bool Application::render(Canvas& canvas, double timeSeconds, Canvas* overlayCanvas, bool* webScrollOnly) {
    if (webScrollOnly != nullptr) *webScrollOnly = false;
    clockSeconds_ = timeSeconds;
    flushNavigation(clockSeconds_);
    navigator_.advanceTransition(clockSeconds_);
    flushNavigation(clockSeconds_);
    syncInputRoot();
    Scene* scene = navigator_.current();
    if (scene == nullptr) return false;

    // 转场只推进目标 Scene；离场 Scene 已暂停并保留当前画面状态。
    scene->advanceFrame(timeSeconds);
    flushNavigation(clockSeconds_);
    navigator_.advanceTransition(clockSeconds_);
    syncInputRoot();
    scene = navigator_.current();
    if (scene == nullptr) return false;

    const auto transition = navigator_.transitionSnapshot();
    const bool preparing = navigator_.transitionPreparing();
    if (transition != std::nullopt) {
        layoutScene(*transition->outgoing);
        layoutScene(*transition->incoming);
    } else {
        layoutScene(*scene);
    }

    View& root = scene->root();
    const bool reuseMain = webScrollOnly != nullptr && transition == std::nullopt && !renderedTransition_ &&
        !viewportDirty_ && renderedRoute_ == currentRouteId() && root.dirtyFlags() == DirtyWebScroll &&
        !canvas.commands().empty();
    if (reuseMain) {
        *webScrollOnly = true;
    } else {
        canvas.clear();
        canvas.drawRect(Rect{0.0F, 0.0F, viewportWidth_, viewportHeight_}, Color::rgba(248, 249, 252));
    }
    if (overlayCanvas != nullptr) overlayCanvas->clear();
    webComponents_.clear();

    if (transition != std::nullopt) {
        std::vector<RouteId> activeRoutes;
        const float width = std::max(0.0F, viewportWidth_);
        const float progress = transition->progress;
        const bool push = transition->kind != TransitionKind::Pop;
        // 两页全宽首尾相接，避免系统 Web 与另一页主 Canvas 在重叠区域产生交叉层级。
        const float outgoingX = push ? -width * progress : width * progress;
        const float incomingX = push ? width * (1.0F - progress) : -width * (1.0F - progress);
        if (push) {
            appendSceneFrame(*transition->outgoing, transition->outgoingRoute, outgoingX,
                             canvas, overlayCanvas, true, !reuseMain);
            if (preparing) {
                // 准备阶段只保持离场画面；入场平台组件按目标布局提前创建，暂不绘制。
                appendPreparingIncoming(*transition->incoming, transition->incomingRoute);
            } else {
                appendSceneFrame(*transition->incoming, transition->incomingRoute, incomingX,
                                 canvas, overlayCanvas, true, !reuseMain);
            }
        } else {
            appendSceneFrame(*transition->incoming, transition->incomingRoute, incomingX,
                             canvas, overlayCanvas, true, !reuseMain);
            appendSceneFrame(*transition->outgoing, transition->outgoingRoute, outgoingX,
                             canvas, overlayCanvas, true, !reuseMain);
        }
        activeRoutes = {transition->outgoingRoute, transition->incomingRoute};
        appendRetainedWebComponents(activeRoutes);
    } else {
        appendSceneFrame(*scene, currentRouteId(), 0.0F, canvas, overlayCanvas, false, !reuseMain);
        appendRetainedWebComponents({currentRouteId()});
    }

    renderedRoute_ = currentRouteId();
    renderedTransition_ = transition != std::nullopt;
    viewportDirty_ = false;
    return !paused_ && (navigator_.transitioning() || scene->needsAnyFrame());
}

void Application::onPause() {
    if (paused_) return;
    input_.cancel();
    navigator_.finishTransition();
    if (navigator_.current() != nullptr) navigator_.current()->pause();
    paused_ = true;
}

void Application::onResume() {
    if (!paused_) return;
    paused_ = false;
    if (navigator_.current() != nullptr) navigator_.current()->onResume();
    viewportDirty_ = true;
    requestFrame();
}

void Application::requestFrame() {
    if (config_.requestFrame) config_.requestFrame();
}

void Application::pushScene(std::unique_ptr<Scene> scene) {
    navigator_.requestPush(std::move(scene));
}

void Application::replaceScene(std::unique_ptr<Scene> scene) {
    navigator_.requestReplace(std::move(scene));
}

void Application::popScene() {
    navigator_.requestPop();
}

View* Application::findView(ViewId id) const {
    return navigator_.current() == nullptr ? nullptr : navigator_.current()->root().findView(id);
}

View* Application::findView(RouteId routeId, ViewId id) {
    return navigator_.findView(routeId, id);
}

GestureOwner Application::dispatchWebPointer(const PointerEvent& event, WebHit hit) {
    if (paused_ || navigator_.current() == nullptr) return GestureOwner::Web;
    clockSeconds_ = event.timeSeconds;
    navigator_.advanceTransition(clockSeconds_);
    flushNavigation(clockSeconds_);
    if (navigator_.transitioning()) {
        input_.cancel();
        return GestureOwner::Scene;
    }
    syncInputRoot();
    const auto owner = input_.dispatchWeb(event, hit);
    flushNavigation(clockSeconds_);
    return owner;
}

bool Application::setWebDocumentHeight(ViewId id, float height) {
    return setWebDocumentHeight(currentRouteId(), id, height);
}

bool Application::setWebDocumentHeight(RouteId routeId, ViewId id, float height) {
    auto* webView = dynamic_cast<WebView*>(findView(routeId, id));
    if (webView == nullptr || !std::isfinite(height)) return false;
    const float updated = std::max(0.0F, height);
    if (webView->documentHeight() == updated) return true;
    webView->setDocumentHeight(updated);
    webView->requestLayout();
    return true;
}

void Application::flushNavigation(double timeSeconds) {
    if (!navigator_.hasPending()) return;
    // 新意图先落定旧转场，再由 Navigator 唯一提交下一组逻辑 Route。
    input_.cancel();
    navigator_.applyPending(timeSeconds);
    syncInputRoot();
    const auto transition = navigator_.transitionSnapshot();
    if (transition == std::nullopt || !navigator_.transitionPreparing()) return;
    // Pop 的入场页已在栈内保留平台资源；只有 Push 到新 Route 才需要等待创建预加载组件。
    if (transition->kind == TransitionKind::Pop) {
        navigator_.armTransition(timeSeconds);
        return;
    }
    layoutScene(*transition->incoming);
    std::vector<WebComponentDescriptor> incomingComponents;
    transition->incoming->root().collectWebComponents(incomingComponents, transition->incoming->root().frame());
    const bool needsPreparation = std::any_of(
        incomingComponents.begin(), incomingComponents.end(),
        [](const WebComponentDescriptor& component) { return component.visible(); });
    if (!needsPreparation) navigator_.armTransition(timeSeconds);
}

void Application::layoutScene(Scene& scene) {
    View& root = scene.root();
    if (viewportDirty_ || (root.dirtyFlags() & DirtyLayout) != 0U) {
        root.measure(Constraints::tight(Size{safeFrame_.width, safeFrame_.height}));
        root.layout(safeFrame_);
    }
    scene.layoutOverlay();
}

void Application::appendSceneFrame(Scene& scene, RouteId routeId, float translationX,
                                   Canvas& canvas, Canvas* overlayCanvas, bool transitioning, bool drawMain) {
    View& root = scene.root();
    const bool translated = translationX != 0.0F;
    if (drawMain) {
        if (translated) canvas.pushTranslation(translationX, 0.0F);
        root.draw(canvas);
        if (translated) canvas.popTranslation();
    }
    if (overlayCanvas != nullptr) {
        if (translated) overlayCanvas->pushTranslation(translationX, 0.0F);
        scene.renderOverlay(*overlayCanvas);
        if (translated) overlayCanvas->popTranslation();
    }
    scene.clearOverlayDirty();

    const size_t first = webComponents_.size();
    root.collectWebComponents(webComponents_, root.frame());
    const Rect viewport{0.0F, 0.0F, viewportWidth_, viewportHeight_};
    for (size_t index = first; index < webComponents_.size(); ++index) {
        auto& component = webComponents_[index];
        component.routeId = routeId;
        component.bounds.x += translationX;
        component.clipBounds.x += translationX;
        // 转场和离场 Route 不新增页内预取，避免平台初始化与导航动画争用 UI 线程。
        if (transitioning || routeId != currentRouteId()) {
            component.preload = false;
            component.transitionPreload = false;
        }
        const Rect translatedClip = component.clipBounds;
        const float left = std::max(translatedClip.left(), viewport.left());
        const float top = std::max(translatedClip.top(), viewport.top());
        const float right = std::min(translatedClip.right(), viewport.right());
        const float bottom = std::min(translatedClip.bottom(), viewport.bottom());
        component.clipBounds = Rect{left, top, std::max(0.0F, right - left), std::max(0.0F, bottom - top)};
        if (transitioning) component.inputEnabled = false;
    }
    root.clearDirty();
}

void Application::appendPreparingIncoming(Scene& scene, RouteId routeId) {
    View& root = scene.root();
    const size_t first = webComponents_.size();
    root.collectWebComponents(webComponents_, root.frame());
    const Rect viewport{0.0F, 0.0F, viewportWidth_, viewportHeight_};
    for (size_t index = first; index < webComponents_.size(); ++index) {
        auto& component = webComponents_[index];
        component.routeId = routeId;
        const Rect clip = component.clipBounds;
        const float left = std::max(clip.left(), viewport.left());
        const float top = std::max(clip.top(), viewport.top());
        const float right = std::min(clip.right(), viewport.right());
        const float bottom = std::min(clip.bottom(), viewport.bottom());
        component.clipBounds = Rect{left, top, std::max(0.0F, right - left), std::max(0.0F, bottom - top)};
        component.inputEnabled = false;
        component.transitionPreload = component.visible();
        component.preload = component.preload || component.transitionPreload;
    }
}

void Application::appendRetainedWebComponents(const std::vector<RouteId>& activeRoutes) {
    for (const auto& route : navigator_.routeStack()) {
        if (std::find(activeRoutes.begin(), activeRoutes.end(), route->id) != activeRoutes.end()) continue;
        const size_t first = webComponents_.size();
        route->scene->root().collectWebComponents(webComponents_, Rect{});
        for (size_t index = first; index < webComponents_.size(); ++index) {
            auto& component = webComponents_[index];
            component.routeId = route->id;
            component.inputEnabled = false;
            component.preload = false;
            component.transitionPreload = false;
        }
    }
}

bool Application::notifyPlatformPrepared(RouteId routeId) {
    if (!navigator_.notifyIncomingPrepared(routeId)) return false;
    requestFrame();
    return true;
}

void Application::syncInputRoot() {
    Scene* scene = navigator_.current();
    View* root = scene == nullptr ? nullptr : &scene->root();
    if (structureRoot_ != root) {
        if (structureRoot_ != nullptr) structureRoot_->setStructureListener(nullptr);
        structureRoot_ = root;
        if (structureRoot_ != nullptr) {
            structureRoot_->setTextMeasurer(config_.measureText);
            structureRoot_->setStructureListener([this] { input_.cancel(clockSeconds_); });
        }
    }
    input_.setRoot(root);
    input_.setOverlay(scene == nullptr ? nullptr : scene->drawer());
}

} // namespace svk
