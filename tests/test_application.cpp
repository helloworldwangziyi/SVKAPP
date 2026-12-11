#include "demo_ids.h"
#include "linked_scene.h"
#include "svkapp/create_application.h"

#include <cmath>
#include <functional>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

using svk::Application;
using svk::Canvas;
using svk::PointerAction;
using svk::PointerEvent;

[[noreturn]] void fail(const char* expression, const char* file, int line) {
    std::ostringstream message;
    message << file << ':' << line << ": check failed: " << expression;
    throw std::runtime_error(message.str());
}

#define CHECK(expression) do { if (!(expression)) fail(#expression, __FILE__, __LINE__); } while (false)
#define CHECK_NEAR(actual, expected, tolerance) do { \
    if (std::fabs((actual) - (expected)) > (tolerance)) fail(#actual " ~= " #expected, __FILE__, __LINE__); \
} while (false)

std::unique_ptr<Application> makeApplication() {
    svk::AppConfig config;
    config.density = 1.0F;
    auto application = svkapp::createApplication(std::move(config));
    application->setViewport(400.0F, 800.0F, svk::Insets{0.0F, 20.0F, 0.0F, 20.0F});
    Canvas canvas;
    application->render(canvas, 0.0);
    CHECK(!canvas.commands().empty());
    return application;
}

void pointer(Application& application, PointerAction action, float x, float y, double time, int id = 0) {
    application.dispatchPointer(PointerEvent{action, id, svk::Point{x, y}, time});
}

void click(Application& application, svk::ViewId id, double time) {
    auto* view = application.findView(id);
    CHECK(view != nullptr);
    const auto frame = view->frame();
    pointer(application, PointerAction::Down, frame.centerX(), frame.centerY(), time);
    pointer(application, PointerAction::Up, frame.centerX(), frame.centerY(), time + 0.04);
}

std::string text(Application& application, svk::ViewId id) {
    auto* view = dynamic_cast<svk::TextView*>(application.findView(id));
    CHECK(view != nullptr);
    return view->text();
}

void testColumnLayout() {
    svk::Column root(1);
    root.layoutParams().width = svk::Dimension::matchParent();
    root.layoutParams().height = svk::Dimension::matchParent();
    root.setPadding(svk::Insets{10.0F, 20.0F, 10.0F, 20.0F});
    root.setSpacing(5.0F);
    auto first = std::make_unique<svk::View>(2);
    first->layoutParams().width = svk::Dimension::matchParent();
    first->layoutParams().height = svk::Dimension::fixed(100.0F);
    auto* firstPointer = first.get();
    root.addChild(std::move(first));
    auto second = std::make_unique<svk::View>(3);
    second->layoutParams().width = svk::Dimension::matchParent();
    second->layoutParams().weight = 1.0F;
    auto* secondPointer = second.get();
    root.addChild(std::move(second));
    root.measure(svk::Constraints::tight(svk::Size{300.0F, 500.0F}));
    root.layout(svk::Rect{0.0F, 0.0F, 300.0F, 500.0F});
    CHECK_NEAR(firstPointer->frame().y, 20.0F, 0.001F);
    CHECK_NEAR(firstPointer->frame().height, 100.0F, 0.001F);
    CHECK_NEAR(secondPointer->frame().y, 125.0F, 0.001F);
    CHECK_NEAR(secondPointer->frame().height, 355.0F, 0.001F);
    CHECK_NEAR(secondPointer->frame().width, 280.0F, 0.001F);
}

void testButtonCancelAndMultiPointer() {
    auto application = makeApplication();
    const auto frame = application->findView(svkapp::demo_ids::homeIncrement)->frame();
    pointer(*application, PointerAction::Down, frame.centerX(), frame.centerY(), 1.0);
    pointer(*application, PointerAction::Move, 0.0F, 0.0F, 1.02);
    pointer(*application, PointerAction::Up, 0.0F, 0.0F, 1.04);
    CHECK(text(*application, svkapp::demo_ids::homeStatus) == "本地状态：0");

    pointer(*application, PointerAction::Down, frame.centerX(), frame.centerY(), 2.0);
    pointer(*application, PointerAction::Cancel, frame.centerX(), frame.centerY(), 2.02);
    pointer(*application, PointerAction::Up, frame.centerX(), frame.centerY(), 2.04);
    CHECK(text(*application, svkapp::demo_ids::homeStatus) == "本地状态：0");

    pointer(*application, PointerAction::Down, frame.centerX(), frame.centerY(), 3.0, 1);
    pointer(*application, PointerAction::Down, frame.centerX(), frame.centerY(), 3.01, 2);
    pointer(*application, PointerAction::Up, frame.centerX(), frame.centerY(), 3.02, 2);
    CHECK(text(*application, svkapp::demo_ids::homeStatus) == "本地状态：0");

    click(*application, svkapp::demo_ids::homeIncrement, 4.0);
    CHECK(text(*application, svkapp::demo_ids::homeStatus) == "本地状态：1");
}

void testNavigationAndStateRestore() {
    auto application = makeApplication();
    click(*application, svkapp::demo_ids::homeIncrement, 1.0);
    click(*application, svkapp::demo_ids::homeDetail, 2.0);
    CHECK(application->activeScene()->name() == "detail");
    CHECK(application->routeCount() == 2);
    Canvas canvas;
    application->render(canvas, 2.1);
    click(*application, svkapp::demo_ids::detailBack, 3.0);
    CHECK(application->activeScene()->name() == "home");
    CHECK(application->routeCount() == 1);
    CHECK(text(*application, svkapp::demo_ids::homeStatus) == "本地状态：1");
    CHECK(!application->handleBack());

    for (int index = 0; index < 20; ++index) {
        const double time = 10.0 + static_cast<double>(index);
        click(*application, svkapp::demo_ids::homeDetail, time);
        CHECK(application->activeScene()->name() == "detail");
        application->render(canvas, time + 0.05);
        CHECK(application->handleBack());
        CHECK(application->activeScene()->name() == "home");
        application->render(canvas, time + 0.10);
    }
    CHECK(application->routeCount() == 1);
}

void testLinkedPagingScrollAndDrawer() {
    auto application = makeApplication();
    click(*application, svkapp::demo_ids::homeLinked, 1.0);
    CHECK(application->activeScene()->name() == "linked");
    auto* linked = dynamic_cast<svkapp::LinkedScene*>(application->activeScene());
    CHECK(linked != nullptr);
    Canvas canvas;
    application->render(canvas, 1.10);

    click(*application, svkapp::demo_ids::linkedTabBase + 1, 2.0);
    application->render(canvas, 2.06);
    application->render(canvas, 2.30);
    CHECK(linked->selectedPage() == 1);
    CHECK_NEAR(linked->pageProgress(), 1.0F, 0.001F);
    CHECK(application->webComponents().size() == 1);
    CHECK(application->webComponents().front().viewId == svkapp::demo_ids::linkedNewsWeb);
    CHECK(application->webComponents().front().html.find("本地 HTML") != std::string::npos);
    const auto webBounds = application->webComponents().front().bounds;
    const auto webFrame = application->findView(svkapp::demo_ids::linkedNewsWeb)->frame();
    CHECK_NEAR(webBounds.x, webFrame.x, 0.001F);
    CHECK_NEAR(webBounds.y, webFrame.y, 0.001F);
    CHECK_NEAR(webBounds.width, webFrame.width, 0.001F);
    CHECK_NEAR(webBounds.height, webFrame.height, 0.001F);

    pointer(*application, PointerAction::Down, 200.0F, 700.0F, 3.0);
    pointer(*application, PointerAction::Move, 200.0F, 600.0F, 3.016);
    pointer(*application, PointerAction::Move, 200.0F, 450.0F, 3.032);
    CHECK_NEAR(linked->outerOffset(), 170.0F, 0.001F);
    application->render(canvas, 3.032);
    CHECK_NEAR(application->webComponents().front().scrollY, 80.0F, 0.001F);
    pointer(*application, PointerAction::Up, 200.0F, 450.0F, 3.048);
    application->render(canvas, 3.064);
    size_t headerCommand = canvas.commands().size();
    size_t topBarCommand = canvas.commands().size();
    size_t titleCommand = canvas.commands().size();
    for (size_t index = 0; index < canvas.commands().size(); ++index) {
        const auto& command = canvas.commands()[index];
        if (const auto* rect = std::get_if<svk::DrawRect>(&command)) {
            if (rect->color.value == svk::Color::rgba(68, 116, 176).value && rect->bounds.y < 20.0F) {
                headerCommand = index;
            }
            if (rect->color.value == svk::Color::rgba(252, 252, 255).value &&
                rect->bounds.y == 20.0F && rect->bounds.height == 60.0F) {
                topBarCommand = index;
            }
        }
        if (const auto* textCommand = std::get_if<svk::DrawText>(&command)) {
            if (textCommand->text == "多视图联动 C") titleCommand = index;
        }
    }
    CHECK(headerCommand < topBarCommand);
    CHECK(topBarCommand < titleCommand);

    pointer(*application, PointerAction::Down, 40.0F, 600.0F, 4.0);
    pointer(*application, PointerAction::Move, 200.0F, 600.0F, 4.032);
    pointer(*application, PointerAction::Up, 200.0F, 600.0F, 4.064);
    application->render(canvas, 4.30);
    CHECK(linked->selectedPage() == 0);
    CHECK_NEAR(linked->pageProgress(), 0.0F, 0.001F);
    CHECK(application->webComponents().empty());

    click(*application, svkapp::demo_ids::linkedMenu, 5.0);
    application->render(canvas, 5.30);
    CHECK_NEAR(linked->drawerProgress(), 1.0F, 0.001F);
    CHECK(application->handleBack());
    CHECK(application->activeScene()->name() == "linked");
    application->render(canvas, 5.60);
    CHECK_NEAR(linked->drawerProgress(), 0.0F, 0.001F);
    CHECK(application->handleBack());
    CHECK(application->activeScene()->name() == "home");
}

void testWebComponentVisibility() {
    auto application = makeApplication();
    click(*application, svkapp::demo_ids::homeLinked, 1.0);
    Canvas canvas;
    application->render(canvas, 1.10);
    CHECK(application->webComponents().empty());

    click(*application, svkapp::demo_ids::linkedTabBase + 1, 2.0);
    application->render(canvas, 2.30);
    CHECK(application->webComponents().size() == 1);

    click(*application, svkapp::demo_ids::linkedMenu, 3.0);
    Canvas overlay;
    application->render(canvas, 3.30, &overlay);
    CHECK(application->webComponents().size() == 1);
    CHECK(!overlay.commands().empty());
    CHECK(application->handleBack());
    application->render(canvas, 3.60, &overlay);
    CHECK(application->webComponents().size() == 1);
    CHECK(overlay.commands().empty());

    CHECK(application->handleBack());
    application->render(canvas, 4.0);
    CHECK(application->activeScene()->name() == "home");
    CHECK(application->webComponents().empty());
}

void testLifecycleCancelsInput() {
    auto application = makeApplication();
    const auto frame = application->findView(svkapp::demo_ids::homeIncrement)->frame();
    pointer(*application, PointerAction::Down, frame.centerX(), frame.centerY(), 1.0);
    application->onPause();
    application->onResume();
    pointer(*application, PointerAction::Up, frame.centerX(), frame.centerY(), 1.04);
    CHECK(text(*application, svkapp::demo_ids::homeStatus) == "本地状态：0");
}

} // namespace

int main() {
    const std::vector<std::pair<std::string, std::function<void()>>> tests{
        {"Column layout", testColumnLayout},
        {"Button cancel and multi pointer", testButtonCancelAndMultiPointer},
        {"Navigation and state restore", testNavigationAndStateRestore},
        {"Linked paging scroll and drawer", testLinkedPagingScrollAndDrawer},
        {"Web component visibility", testWebComponentVisibility},
        {"Lifecycle cancels input", testLifecycleCancelsInput},
    };
    int failed = 0;
    for (const auto& test : tests) {
        try {
            test.second();
            std::cout << "[PASS] " << test.first << '\n';
        } catch (const std::exception& error) {
            ++failed;
            std::cerr << "[FAIL] " << test.first << ": " << error.what() << '\n';
        }
    }
    std::cout << tests.size() - static_cast<size_t>(failed) << '/' << tests.size() << " tests passed\n";
    return failed == 0 ? 0 : 1;
}
