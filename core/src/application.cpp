#include "svk/application.h"

#include <utility>

namespace svk {

Application::Application(AppConfig config) : config_(std::move(config)), navigator_(*this) {}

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

bool Application::render(Canvas& canvas, double timeSeconds, Canvas* overlayCanvas) {
    flushNavigation();
    syncInputRoot();
    Scene* scene = navigator_.current();
    if (scene == nullptr) return false;

    scene->onFrame(timeSeconds);
    flushNavigation();
    syncInputRoot();
    scene = navigator_.current();
    View& root = scene->root();
    if (viewportDirty_ || (root.dirtyFlags() & DirtyLayout) != 0U) {
        root.measure(Constraints::tight(Size{safeFrame_.width, safeFrame_.height}));
        root.layout(safeFrame_);
    }

    canvas.clear();
    canvas.drawRect(Rect{0.0F, 0.0F, viewportWidth_, viewportHeight_}, Color::rgba(248, 249, 252));
    root.draw(canvas);
    if (overlayCanvas != nullptr) {
        overlayCanvas->clear();
        scene->drawOverlay(*overlayCanvas);
    }
    webComponents_.clear();
    root.collectWebComponents(webComponents_, root.frame());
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

void Application::flushNavigation() {
    if (!navigator_.hasPending()) return;
    input_.cancel();
    navigator_.applyPending();
    syncInputRoot();
}

void Application::syncInputRoot() {
    input_.setRoot(navigator_.current() == nullptr ? nullptr : &navigator_.current()->root());
}

} // namespace svk
