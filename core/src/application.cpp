#include "svk/application.h"

#include "svk/web_view.h"

#include <cmath>
#include <utility>

namespace svk {

Application::Application(AppConfig config)
    : config_(std::move(config)), navigator_(*this), input_(config_.density) {}

Application::~Application() {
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
    syncInputRoot();
    const bool handled = input_.dispatch(event);
    flushNavigation();
    syncInputRoot();
    return handled;
}

bool Application::handleBack() {
    if (paused_ || navigator_.current() == nullptr) return false;
    input_.cancel();
    if (navigator_.current()->handleBack()) return true;
    if (navigator_.size() <= 1) return false;
    navigator_.requestPop();
    flushNavigation();
    syncInputRoot();
    return true;
}

bool Application::render(Canvas& canvas, double timeSeconds, Canvas* overlayCanvas, bool* webScrollOnly) {
    if (webScrollOnly != nullptr) *webScrollOnly = false;
    flushNavigation();
    syncInputRoot();
    Scene* scene = navigator_.current();
    if (scene == nullptr) return false;

    // 动画只推进状态并标 dirty；onFrame 提交的导航必须在读取 root 前落定。
    scene->onFrame(timeSeconds);
    flushNavigation();
    syncInputRoot();
    scene = navigator_.current();
    View& root = scene->root();
    // 当前实现按根子树整体重排，布局结果同时供自绘、命中和 Web 几何使用。
    if (viewportDirty_ || (root.dirtyFlags() & DirtyLayout) != 0U) {
        root.measure(Constraints::tight(Size{safeFrame_.width, safeFrame_.height}));
        root.layout(safeFrame_);
    }

    // 仅 Web 内部偏移变化时保留主命令缓冲区，Overlay 和 Web 描述仍在下方完整更新。
    if (webScrollOnly != nullptr && !viewportDirty_ && renderedRoute_ == currentRouteId() &&
        root.dirtyFlags() == DirtyWebScroll && !canvas.commands().empty()) {
        *webScrollOnly = true;
    } else {
        canvas.clear();
        canvas.drawRect(Rect{0.0F, 0.0F, viewportWidth_, viewportHeight_}, Color::rgba(248, 249, 252));
        root.draw(canvas);
    }
    if (overlayCanvas != nullptr) {
        overlayCanvas->clear();
        scene->drawOverlay(*overlayCanvas);
    }
    webComponents_.clear();
    root.collectWebComponents(webComponents_, root.frame());
    renderedRoute_ = currentRouteId();
    root.clearDirty();
    viewportDirty_ = false;
    return !paused_ && scene->needsFrame();
}

void Application::onPause() {
    if (paused_) return;
    input_.cancel();
    if (navigator_.current() != nullptr) navigator_.current()->onPause();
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

void Application::popScene() {
    navigator_.requestPop();
}

View* Application::findView(ViewId id) const {
    return navigator_.current() == nullptr ? nullptr : navigator_.current()->root().findView(id);
}

GestureOwner Application::dispatchWebPointer(const PointerEvent& event, WebHit hit) {
    if (paused_ || navigator_.current() == nullptr) return GestureOwner::Web;
    syncInputRoot();
    const auto owner = input_.dispatchWeb(event, hit);
    flushNavigation();
    return owner;
}

bool Application::setWebDocumentHeight(ViewId id, float height) {
    auto* webView = dynamic_cast<WebView*>(findView(id));
    if (webView == nullptr || !std::isfinite(height)) return false;
    const float updated = std::max(0.0F, height);
    if (webView->documentHeight() == updated) return true;
    webView->setDocumentHeight(updated);
    webView->requestLayout();
    return true;
}

void Application::flushNavigation() {
    if (!navigator_.hasPending()) return;
    // 所有导航共用同一边界：先取消旧页输入，再提交 Route，最后重绑命中根。
    input_.cancel();
    navigator_.applyPending();
    syncInputRoot();
}

void Application::syncInputRoot() {
    input_.setRoot(navigator_.current() == nullptr ? nullptr : &navigator_.current()->root());
}

} // namespace svk
