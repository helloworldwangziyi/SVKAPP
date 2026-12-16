#include "demo_ids.h"
#include "demo_urls.h"
#include "dual_web_scene.h"
#include "linked_scene.h"
#include "svkapp/create_application.h"
#include "svk/drawer.h"
#include "svk/pager.h"
#include "svk/pager_view.h"
#include "svk/scroll.h"
#include "svk/scroll_view.h"
#include "svk/web_view.h"

#include <algorithm>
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

void dispatchClick(Application& application, svk::ViewId id, double time) {
    auto* view = application.findView(id);
    CHECK(view != nullptr);
    const auto frame = view->frame();
    pointer(application, PointerAction::Down, frame.centerX(), frame.centerY(), time);
    pointer(application, PointerAction::Up, frame.centerX(), frame.centerY(), time + 0.04);
}

void click(Application& application, svk::ViewId id, double time) {
    const auto route = application.currentRouteId();
    dispatchClick(application, id, time);
    if (route != application.currentRouteId() && application.transitioning()) {
        Canvas canvas;
        application.render(canvas, time + 0.30);
    }
}

// 测试不具备真实平台宿主，用一次渲染暴露 preload 描述，再模拟宿主完成入场准备。
void settleWithPlatform(Application& application, double time) {
    Canvas canvas;
    application.render(canvas, time);
    if (application.notifyPlatformPrepared(application.currentRouteId())) {
        application.render(canvas, time + 0.01);
        application.render(canvas, time + 0.31);
    }
}

const svk::DrawText* findText(const Canvas& canvas, const std::string& value) {
    for (const auto& command : canvas.commands()) {
        if (const auto* text = std::get_if<svk::DrawText>(&command); text != nullptr && text->text == value) {
            return text;
        }
    }
    return nullptr;
}

std::vector<float> translationX(const Canvas& canvas) {
    std::vector<float> values;
    for (const auto& command : canvas.commands()) {
        if (const auto* translation = std::get_if<svk::PushTranslation>(&command)) {
            values.push_back(translation->x);
        }
    }
    return values;
}

bool hasTranslation(const Canvas& canvas) {
    return !translationX(canvas).empty();
}

void revealLinked(Application& application, double time) {
    auto* linked = dynamic_cast<svkapp::LinkedScene*>(application.activeScene());
    CHECK(linked != nullptr);
    auto* tab = application.findView(svkapp::demo_ids::linkedTabBase);
    CHECK(tab != nullptr);
    const auto frame = tab->frame();
    const float revealDistance = linked->entryRevealOffset();
    CHECK(revealDistance > 0.0F);
    pointer(application, PointerAction::Down, frame.centerX(), frame.centerY(), time);
    pointer(application, PointerAction::Move, frame.centerX(),
            frame.centerY() - revealDistance, time + 0.20);
    Canvas canvas;
    application.render(canvas, time + 0.20);
    pointer(application, PointerAction::Up, frame.centerX(),
            frame.centerY() - revealDistance, time + 0.24);
    application.render(canvas, time + 0.25);
    CHECK_NEAR(linked->entryRevealOffset(), 0.0F, 0.001F);
}

std::string text(Application& application, svk::ViewId id) {
    auto* view = dynamic_cast<svk::TextView*>(application.findView(id));
    CHECK(view != nullptr);
    return view->text();
}

class ProbeScene final : public svk::Scene {
public:
    ProbeScene(const std::string& name, std::vector<std::string>& events)
        : Scene(name), root_(1), events_(events) {
        root_.layoutParams().width = svk::Dimension::matchParent();
        root_.layoutParams().height = svk::Dimension::matchParent();
        attachRoot(root_);
    }

    ~ProbeScene() override { events_.push_back(name() + ":destroy"); }
    svk::View& root() override { return root_; }
    void onStart() override { events_.push_back(name() + ":start"); }
    void onResume() override { events_.push_back(name() + ":resume"); }
    void onPause() override { events_.push_back(name() + ":pause"); }
    void onStop() override { events_.push_back(name() + ":stop"); }

private:
    svk::Column root_;
    std::vector<std::string>& events_;
};

void testDynamicViewTreeCancelsInputAndRemovesWeb() {
    std::vector<std::string> events;
    Application application(svk::AppConfig{});
    auto scene = std::make_unique<ProbeScene>("dynamic", events);
    auto* root = static_cast<svk::ViewGroup*>(&scene->root());
    int clicks = 0;
    auto button = std::make_unique<svk::Button>(77, "删除", 16.0F);
    button->layoutParams().width = svk::Dimension::fixed(120.0F);
    button->layoutParams().height = svk::Dimension::fixed(48.0F);
    button->setOnClick([&clicks] { ++clicks; });
    auto* buttonView = button.get();
    root->addChild(std::move(button));
    root->addChild(std::make_unique<svk::WebView>(99, "<p>动态节点</p>"));
    application.setInitialScene(std::move(scene));
    application.setViewport(400.0F, 800.0F, svk::Insets{});
    Canvas canvas;
    application.render(canvas, 0.0);
    CHECK(application.webComponents().size() == 1);

    dispatchClick(application, 77, 1.0);
    CHECK(clicks == 1);
    pointer(application, PointerAction::Down, 60.0F, 24.0F, 2.0);
    CHECK(buttonView->pressed());
    auto removed = root->removeChild(77);
    CHECK(removed != nullptr);
    CHECK(!buttonView->pressed());
    CHECK(removed->parent() == nullptr);
    CHECK(!application.dispatchPointer(PointerEvent{PointerAction::Up, 0, {60.0F, 24.0F}, 2.04}));
    CHECK(clicks == 1);
    CHECK(root->removeChild(1000) == nullptr);

    root->insertChild(root->children().size(), std::move(removed));
    CHECK(root->moveChild(77, 0));
    CHECK(root->children().front()->id() == 77);
    CHECK(application.findView(77) == buttonView);
    CHECK(root->removeChild(99) != nullptr);
    application.render(canvas, 3.0);
    CHECK(application.webComponents().empty());
}

void testTextMeasurementInjection() {
    svk::AppConfig config;
    bool boldSeen = false;
    config.measureText = [&boldSeen](const std::string&, float textSize, bool bold) {
        boldSeen = boldSeen || bold;
        return textSize * 6.0F;
    };
    std::vector<std::string> events;
    Application application(std::move(config));
    auto scene = std::make_unique<ProbeScene>("text", events);
    auto* root = static_cast<svk::ViewGroup*>(&scene->root());
    auto* text = static_cast<svk::TextView*>(&root->addChild(
        std::make_unique<svk::TextView>(60, "中文", 20.0F)));
    application.setInitialScene(std::move(scene));
    application.setViewport(400.0F, 800.0F, svk::Insets{});
    Canvas canvas;
    application.render(canvas, 0.0);
    CHECK_NEAR(text->measuredSize().width, 120.0F, 0.001F);

    auto bold = std::make_unique<svk::TextView>(61, "粗体", 20.0F);
    bold->setBold(true);
    auto* boldView = bold.get();
    root->insertChild(0, std::move(bold));
    application.render(canvas, 1.0);
    CHECK_NEAR(boldView->measuredSize().width, 120.0F, 0.001F);
    CHECK(boldSeen);
}

void testReplaceNavigation() {
    std::vector<std::string> events;
    Application application(svk::AppConfig{});
    application.setInitialScene(std::make_unique<ProbeScene>("A", events));
    application.setViewport(400.0F, 800.0F, svk::Insets{});
    Canvas canvas;
    application.render(canvas, 0.0);
    application.pushScene(std::make_unique<ProbeScene>("B", events));
    application.render(canvas, 1.0);
    application.render(canvas, 1.3);
    CHECK(application.routeCount() == 2);
    const auto replacedRoute = application.currentRouteId();

    events.clear();
    application.replaceScene(std::make_unique<ProbeScene>("C", events));
    application.render(canvas, 2.0);
    CHECK(application.routeCount() == 2);
    CHECK(application.activeScene()->name() == "C");
    CHECK(application.currentRouteId() != replacedRoute);
    application.render(canvas, 2.3);
    CHECK(application.activeScene()->name() == "C");
    CHECK(application.routeCount() == 2);
    CHECK(std::find(events.begin(), events.end(), "B:pause") != events.end());
    CHECK(std::find(events.begin(), events.end(), "B:stop") != events.end());
    CHECK(std::find(events.begin(), events.end(), "B:destroy") != events.end());
    CHECK(std::find(events.begin(), events.end(), "C:start") != events.end());
    CHECK(std::find(events.begin(), events.end(), "C:resume") != events.end());

    CHECK(application.handleBack());
    application.render(canvas, 3.0);
    application.render(canvas, 3.3);
    CHECK(application.routeCount() == 1);
    CHECK(application.activeScene()->name() == "A");

    Application empty(svk::AppConfig{});
    empty.replaceScene(std::make_unique<ProbeScene>("ignored", events));
    CHECK(empty.routeCount() == 0);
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

void testRowLayout() {
    svk::Row root(1);
    root.layoutParams().width = svk::Dimension::matchParent();
    root.layoutParams().height = svk::Dimension::matchParent();
    root.setPadding(svk::Insets{10.0F, 20.0F, 10.0F, 20.0F});
    root.setSpacing(5.0F);
    auto first = std::make_unique<svk::View>(2);
    first->layoutParams().width = svk::Dimension::fixed(100.0F);
    first->layoutParams().height = svk::Dimension::matchParent();
    first->layoutParams().margin = svk::Insets{5.0F, 10.0F, 5.0F, 10.0F};
    auto* firstPointer = first.get();
    root.addChild(std::move(first));
    auto second = std::make_unique<svk::View>(3);
    second->layoutParams().height = svk::Dimension::matchParent();
    second->layoutParams().weight = 1.0F;
    auto* secondPointer = second.get();
    root.addChild(std::move(second));
    root.measure(svk::Constraints::tight(svk::Size{400.0F, 200.0F}));
    root.layout(svk::Rect{0.0F, 0.0F, 400.0F, 200.0F});
    CHECK_NEAR(firstPointer->frame().x, 15.0F, 0.001F);
    CHECK_NEAR(firstPointer->frame().y, 30.0F, 0.001F);
    CHECK_NEAR(firstPointer->frame().width, 100.0F, 0.001F);
    CHECK_NEAR(firstPointer->frame().height, 140.0F, 0.001F);
    CHECK_NEAR(secondPointer->frame().x, 125.0F, 0.001F);
    CHECK_NEAR(secondPointer->frame().y, 20.0F, 0.001F);
    CHECK_NEAR(secondPointer->frame().width, 265.0F, 0.001F);
    CHECK_NEAR(secondPointer->frame().height, 160.0F, 0.001F);
}

void testPagerModel() {
    svk::PagerModel pager(3);
    pager.beginDrag();
    pager.dragTo(2.8F);
    pager.settleFromDrag(2.8F, 1.0);
    CHECK(pager.selectedPage() == 1);
    CHECK(pager.advance(1.09));
    CHECK(pager.progress() > 1.0F && pager.progress() < 2.8F);
    CHECK(pager.advance(1.18));
    CHECK_NEAR(pager.progress(), 1.0F, 0.001F);
    CHECK(!pager.animating());
    CHECK(!pager.advance(1.19));

    pager.beginDrag();
    pager.dragTo(1.8F);
    pager.settleFromDrag(1.95F, 2.0);
    CHECK(pager.selectedPage() == 2);
    pager.advance(2.18);
    pager.beginDrag();
    pager.dragTo(0.1F);
    pager.settleFromDrag(0.0F, 3.0);
    CHECK(pager.selectedPage() == 1);
    pager.advance(3.18);
    pager.animateTo(2, 4.0);
    pager.finishImmediately();
    CHECK(pager.selectedPage() == 2);
    CHECK_NEAR(pager.progress(), 2.0F, 0.001F);
    CHECK(!pager.animating());
}

void testScrollAndFlingModels() {
    svk::ScrollModel scroll;
    scroll.setExtents(1200.0F, 500.0F);
    CHECK_NEAR(scroll.maxOffset(), 700.0F, 0.001F);
    CHECK_NEAR(scroll.scrollBy(800.0F), 700.0F, 0.001F);
    CHECK_NEAR(scroll.offset(), 700.0F, 0.001F);
    CHECK_NEAR(scroll.scrollBy(-800.0F), -700.0F, 0.001F);
    scroll.setOffset(300.0F);
    scroll.setExtents(900.0F, 500.0F);
    CHECK_NEAR(scroll.offset(), 300.0F, 0.001F);
    scroll.setOffset(800.0F);
    CHECK_NEAR(scroll.offset(), 400.0F, 0.001F);
    scroll.setExtents(300.0F, 500.0F);
    CHECK_NEAR(scroll.offset(), 0.0F, 0.001F);

    svk::FlingModel fling;
    float distance = 0.0F;
    fling.start(1000.0F, 1.0);
    fling.advance(1.05, 5.0F, 20.0F, [&distance](float delta) {
        distance += delta;
        return true;
    });
    const float factor = std::exp(-0.25F);
    CHECK_NEAR(distance, 1000.0F * (1.0F - factor) / 5.0F, 0.001F);
    CHECK_NEAR(fling.velocity(), 1000.0F * factor, 0.001F);
    CHECK(fling.active());
    fling.advance(1.10, 5.0F, 20.0F, [](float) { return false; });
    CHECK(!fling.active());
    CHECK_NEAR(fling.velocity(), 0.0F, 0.001F);
}

void testScrollAndListViews() {
    svk::ListView list(1, 2, 1.0F);
    list.layoutParams().width = svk::Dimension::matchParent();
    list.layoutParams().height = svk::Dimension::matchParent();
    list.setSpacing(10.0F);
    for (int index = 0; index < 4; ++index) {
        auto item = std::make_unique<svk::View>(static_cast<svk::ViewId>(10 + index));
        item->layoutParams().width = svk::Dimension::matchParent();
        item->layoutParams().height = svk::Dimension::fixed(100.0F);
        list.addItem(std::move(item));
    }
    list.measure(svk::Constraints::tight(svk::Size{200.0F, 300.0F}));
    list.layout(svk::Rect{0.0F, 0.0F, 200.0F, 300.0F});
    CHECK_NEAR(list.contentExtent(), 430.0F, 0.001F);
    CHECK_NEAR(list.maxOffset(), 130.0F, 0.001F);
    CHECK_NEAR(list.scrollContentBy(50.0F), 50.0F, 0.001F);
    list.layout(list.frame());
    CHECK_NEAR(list.findView(2)->frame().y, -50.0F, 0.001F);

    list.cancelMotion();
    list.setContentExtent(300.0F);
    CHECK_NEAR(list.offset(), 0.0F, 0.001F);
    list.setContentExtent(430.0F);
    CHECK_NEAR(list.offset(), 50.0F, 0.001F);
    list.scrollBy(20.0F);
    list.setContentExtent(300.0F);
    list.setContentExtent(430.0F);
    CHECK_NEAR(list.offset(), 0.0F, 0.001F);
}

void testPagerViewAndGestureInterception() {
    svk::PagerView pager(100, 2);
    pager.layoutParams().width = svk::Dimension::matchParent();
    pager.layoutParams().height = svk::Dimension::matchParent();
    std::array<svk::ScrollView*, 2> pages{};
    std::array<int, 2> clicks{};
    for (int index = 0; index < 2; ++index) {
        auto button = std::make_unique<svk::Button>(
            static_cast<svk::ViewId>(110 + index), index == 0 ? "zero" : "one", 16.0F);
        button->layoutParams().width = svk::Dimension::fixed(100.0F);
        button->layoutParams().height = svk::Dimension::fixed(500.0F);
        button->setOnClick([&clicks, index] { ++clicks[index]; });
        auto page = std::make_unique<svk::ScrollView>(
            static_cast<svk::ViewId>(120 + index), 1.0F, std::move(button));
        page->layoutParams().height = svk::Dimension::matchParent();
        pages[index] = page.get();
        pager.addPage(std::move(page));
    }
    pager.measure(svk::Constraints::tight(svk::Size{300.0F, 400.0F}));
    pager.layout(svk::Rect{0.0F, 0.0F, 300.0F, 400.0F});
    svk::InputDispatcher input(1.0F);
    input.setRoot(&pager);
    input.dispatch({PointerAction::Down, 0, {250.0F, 50.0F}, 0.0});
    input.dispatch({PointerAction::Move, 0, {50.0F, 50.0F}, 0.5});
    CHECK(input.target() == &pager);
    CHECK(pager.progress() > 0.6F);
    input.dispatch({PointerAction::Up, 0, {50.0F, 50.0F}, 0.6});
    CHECK(pager.selectedPage() == 1);
    CHECK(pager.needsFrame());
    pager.advanceFrame(1.0);
    pager.layout(pager.frame());
    CHECK_NEAR(pager.progress(), 1.0F, 0.001F);
    CHECK_NEAR(pages[1]->frame().x, 0.0F, 0.001F);

    input.dispatch({PointerAction::Down, 0, {50.0F, 200.0F}, 2.0});
    input.dispatch({PointerAction::Move, 0, {50.0F, 100.0F}, 2.05});
    CHECK(input.target() == pages[1]);
    CHECK_NEAR(pages[1]->offset(), 100.0F, 0.001F);
    input.dispatch({PointerAction::Up, 0, {50.0F, 100.0F}, 2.20});
    CHECK(clicks[0] == 0 && clicks[1] == 0);

    // 未超过拖动阈值的按下/抬起仍由 Button 接收，父容器不能吞掉点击。
    input.dispatch({PointerAction::Down, 0, {50.0F, 200.0F}, 3.0});
    input.dispatch({PointerAction::Up, 0, {50.0F, 200.0F}, 3.04});
    CHECK(clicks[1] == 1);

    Canvas canvas;
    pager.draw(canvas);
    CHECK(findText(canvas, "zero") == nullptr);
    CHECK(findText(canvas, "one") != nullptr);
    input.cancel();
}

void testPagerViewPlatformPreload() {
    svk::PagerView pager(100, 3);
    for (int index = 0; index < 3; ++index) {
        auto page = std::make_unique<svk::WebView>(
            static_cast<svk::ViewId>(110 + index), svk::WebUrl{"https://example.com"});
        page->layoutParams().height = svk::Dimension::matchParent();
        pager.addPage(std::move(page));
    }
    pager.measure(svk::Constraints::tight(svk::Size{300.0F, 400.0F}));
    pager.layout(svk::Rect{0.0F, 0.0F, 300.0F, 400.0F});
    std::vector<svk::WebComponentDescriptor> components;
    pager.collectWebComponents(components, pager.frame());
    CHECK(components.size() == 3);
    CHECK(components[0].visible());
    CHECK(!components[1].preload && !components[2].preload);

    pager.setOffscreenPageLimit(1);
    components.clear();
    pager.collectWebComponents(components, pager.frame());
    CHECK(!components[0].preload);
    CHECK(components[1].preload);
    CHECK(!components[1].visible());
    CHECK(!components[1].inputEnabled);
    CHECK(!components[1].transitionPreload);
    CHECK(!components[2].preload);

    // 目标页立即成为新的选中页，预取范围随之移动；页内预取不得请求 Route 确认。
    pager.animateToPage(2, 1.0);
    components.clear();
    pager.collectWebComponents(components, pager.frame());
    CHECK(!components[0].preload);
    CHECK(components[1].preload);
    CHECK(components[2].preload);
    CHECK(!components[2].transitionPreload);
    pager.advanceFrame(1.2);
    pager.layout(pager.frame());
    components.clear();
    pager.collectWebComponents(components, pager.frame());
    CHECK(components[2].visible());
    CHECK(!components[2].preload);

    pager.setOffscreenPageLimit(-1);
    components.clear();
    pager.collectWebComponents(components, pager.frame());
    CHECK(!components[0].preload && !components[1].preload && !components[2].preload);
}

void testDrawerView() {
    svk::DrawerView drawer(1, 1.0F, 2, "统一菜单");
    drawer.setBodyTopOffset(60.0F);
    int clicks = 0;
    auto& item = drawer.addItem(3, "双 Web", [&clicks] { ++clicks; });
    const svk::Rect sceneFrame{0.0F, 20.0F, 400.0F, 760.0F};
    drawer.layoutOverlay(sceneFrame);
    drawer.setOpen(true, 1.0);
    drawer.advance(1.11);
    CHECK(drawer.progress() > 0.0F && drawer.progress() < 1.0F);
    CHECK(drawer.needsFrame());
    drawer.advance(1.22);
    drawer.layoutOverlay(sceneFrame);
    CHECK_NEAR(drawer.progress(), 1.0F, 0.001F);
    CHECK(!drawer.needsFrame());
    CHECK_NEAR(drawer.frame().x, 264.0F, 0.001F);
    CHECK_NEAR(drawer.frame().y, 80.0F, 0.001F);
    CHECK_NEAR(drawer.frame().width, 136.0F, 0.001F);
    CHECK_NEAR(drawer.frame().height, 700.0F, 0.001F);
    CHECK_NEAR(item.frame().x, 280.0F, 0.001F);
    CHECK_NEAR(item.frame().y, 162.0F, 0.001F);
    CHECK_NEAR(item.frame().width, 104.0F, 0.001F);
    CHECK_NEAR(item.frame().height, 46.0F, 0.001F);

    const svk::Point itemCenter{item.frame().centerX(), item.frame().centerY()};
    auto* itemTarget = drawer.hitTest(itemCenter);
    CHECK(itemTarget == &item);
    itemTarget->onPointerEvent(svk::PointerEvent{svk::PointerAction::Down, 0, itemCenter, 1.30});
    itemTarget->onPointerEvent(svk::PointerEvent{svk::PointerAction::Up, 0, itemCenter, 1.34});
    CHECK(clicks == 1);

    const svk::Point outside{10.0F, 100.0F};
    auto* maskTarget = drawer.hitTest(outside);
    CHECK(maskTarget == &drawer);
    maskTarget->onPointerEvent(svk::PointerEvent{svk::PointerAction::Down, 0, outside, 2.0});
    maskTarget->onPointerEvent(svk::PointerEvent{svk::PointerAction::Up, 0, outside, 2.04});
    drawer.advance(2.26);
    CHECK_NEAR(drawer.progress(), 0.0F, 0.001F);

    drawer.setOpen(true, 3.0);
    drawer.advance(3.22);
    CHECK(drawer.handleBack());
    drawer.advance(3.44);
    CHECK_NEAR(drawer.progress(), 0.0F, 0.001F);
    CHECK(!drawer.handleBack());
}

void testDrawerFrameRequests() {
    svk::AppConfig config;
    config.density = 1.0F;
    int requests = 0;
    config.requestFrame = [&requests] { ++requests; };
    auto application = svkapp::createApplication(std::move(config));
    application->setViewport(400.0F, 800.0F, svk::Insets{0.0F, 20.0F, 0.0F, 20.0F});
    Canvas canvas;
    application->render(canvas, 0.0);
    click(*application, svkapp::demo_ids::homeLinked, 1.0);
    application->render(canvas, 1.10);

    click(*application, svkapp::demo_ids::linkedMenu, 2.0);
    application->render(canvas, 2.30);
    int before = requests;
    click(*application, svkapp::demo_ids::linkedMenu, 3.0);
    CHECK(requests > before);
    application->render(canvas, 3.60);
    before = requests;
    click(*application, svkapp::demo_ids::linkedMenu, 4.0);
    CHECK(requests > before);
    application->render(canvas, 4.30);
    CHECK(dynamic_cast<svkapp::LinkedScene*>(application->activeScene())->drawerProgress() > 0.99F);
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

void testTransitionFramesAndInputGate() {
    auto application = makeApplication();
    Canvas canvas;
    dispatchClick(*application, svkapp::demo_ids::homeDetail, 1.0);
    CHECK(application->activeScene()->name() == "detail");
    CHECK(application->transitioning());

    application->render(canvas, 1.04);
    CHECK_NEAR(application->transitionProgress(), 0.0F, 0.001F);
    CHECK(findText(canvas, "自绘详情 B") != nullptr);
    auto offsets = translationX(canvas);
    CHECK(offsets.size() == 1);
    CHECK_NEAR(offsets[0], 400.0F, 0.001F);

    application->render(canvas, 1.16);
    CHECK(application->transitionProgress() > 0.0F);
    CHECK(application->transitionProgress() < 1.0F);
    offsets = translationX(canvas);
    CHECK(offsets.size() == 2);
    CHECK_NEAR(offsets[0], -350.0F, 0.001F);
    CHECK_NEAR(offsets[1], 50.0F, 0.001F);

    dispatchClick(*application, svkapp::demo_ids::detailBack, 1.17);
    CHECK(application->routeCount() == 2);
    CHECK(application->activeScene()->name() == "detail");

    application->render(canvas, 1.30);
    CHECK(!application->transitioning());
    CHECK(!hasTranslation(canvas));
    CHECK_NEAR(findText(canvas, "自绘详情 B")->bounds.x, 24.0F, 0.001F);

    dispatchClick(*application, svkapp::demo_ids::detailBack, 2.0);
    CHECK(application->activeScene()->name() == "home");
    CHECK(application->routeCount() == 1);
    CHECK(application->transitioning());
    application->render(canvas, 2.04);
    CHECK(findText(canvas, "自绘详情 B") != nullptr);
    offsets = translationX(canvas);
    CHECK(offsets.size() == 1);
    CHECK_NEAR(offsets[0], -400.0F, 0.001F);

    application->render(canvas, 2.16);
    CHECK(findText(canvas, "自绘详情 B") != nullptr);
    offsets = translationX(canvas);
    CHECK(offsets.size() == 2);
    CHECK_NEAR(offsets[0], -50.0F, 0.001F);
    CHECK_NEAR(offsets[1], 350.0F, 0.001F);
    application->render(canvas, 2.30);
    CHECK(!application->transitioning());
    CHECK(findText(canvas, "自绘详情 B") == nullptr);
    CHECK_NEAR(findText(canvas, "SVKApp 自绘首页")->bounds.x, 24.0F, 0.001F);
    CHECK(!hasTranslation(canvas));

    dispatchClick(*application, svkapp::demo_ids::homeDetail, 3.0);
    CHECK(application->transitioning());
    application->render(canvas, NAN);
    CHECK(!application->transitioning());
    CHECK(application->activeScene()->name() == "detail");
}

void testTransitionLifecycleAndInterruption() {
    std::vector<std::string> events;
    Application application(svk::AppConfig{});
    application.setInitialScene(std::make_unique<ProbeScene>("A", events));
    application.setViewport(400.0F, 800.0F, svk::Insets{});
    Canvas canvas;
    application.render(canvas, 0.0);
    events.clear();

    application.pushScene(std::make_unique<ProbeScene>("B", events));
    application.render(canvas, 1.0);
    CHECK(application.transitioning());
    CHECK(events.size() == 2);
    CHECK(events[0] == "A:pause");
    CHECK(events[1] == "B:start");

    application.render(canvas, 1.10);
    CHECK(application.transitioning());
    application.onPause();
    CHECK(!application.transitioning());
    CHECK(events.size() == 4);
    CHECK(events[2] == "B:resume");
    CHECK(events[3] == "B:pause");
    application.onResume();
    CHECK(events.size() == 5);
    CHECK(events[4] == "B:resume");

    events.clear();
    application.popScene();
    application.render(canvas, 2.0);
    CHECK(application.activeScene()->name() == "A");
    CHECK(application.findView(2, 1) != nullptr);
    CHECK(events.size() == 1);
    CHECK(events[0] == "B:pause");

    application.render(canvas, 2.10);
    CHECK(application.findView(2, 1) != nullptr);
    CHECK(events.size() == 1);
    application.render(canvas, 2.30);
    CHECK(!application.transitioning());
    CHECK(application.findView(2, 1) == nullptr);
    CHECK(events.size() == 4);
    CHECK(events[1] == "B:stop");
    CHECK(events[2] == "B:destroy");
    CHECK(events[3] == "A:resume");

    events.clear();
    application.pushScene(std::make_unique<ProbeScene>("C", events));
    application.render(canvas, 3.0);
    CHECK(application.transitioning());
    CHECK(application.handleBack());
    CHECK(application.activeScene()->name() == "A");
    CHECK(application.routeCount() == 1);
    application.render(canvas, 3.30);
    CHECK(!application.transitioning());
    CHECK(application.routeCount() == 1);
}

void testLinkedInitialTabClick() {
    auto application = makeApplication();
    click(*application, svkapp::demo_ids::homeLinked, 1.0);
    Canvas canvas;
    application->render(canvas, 1.10);
    auto* linked = dynamic_cast<svkapp::LinkedScene*>(application->activeScene());
    CHECK(linked != nullptr);
    CHECK(linked->entryRevealOffset() > 0.0F);
    CHECK(application->webComponents()[0].preload);
    CHECK(!application->webComponents()[0].transitionPreload);

    // 首次进入尚未展开正文时，Tab 点击与上滑展开是两种独立手势。
    click(*application, svkapp::demo_ids::linkedTabBase + 1, 2.0);
    application->render(canvas, 2.30);
    CHECK(linked->selectedPage() == 1);
    CHECK_NEAR(linked->pageProgress(), 1.0F, 0.001F);
    CHECK(linked->entryRevealOffset() > 0.0F);
}

void testLinkedPagingScrollAndDrawer() {
    auto application = makeApplication();
    click(*application, svkapp::demo_ids::homeLinked, 1.0);
    CHECK(application->activeScene()->name() == "linked");
    auto* linked = dynamic_cast<svkapp::LinkedScene*>(application->activeScene());
    CHECK(linked != nullptr);
    Canvas canvas;
    application->render(canvas, 1.10);
    CHECK_NEAR(linked->entryRevealOffset(), 650.0F, 0.001F);
    CHECK_NEAR(application->findView(svkapp::demo_ids::linkedTabBase)->frame().y, 735.0F, 0.001F);
    CHECK_NEAR(application->findView(svkapp::demo_ids::linkedNewsWeb)->frame().y, 780.0F, 0.001F);
    CHECK(application->webComponents().size() == 2);
    CHECK(!application->webComponents()[0].visible());
    CHECK(!application->webComponents()[1].visible());
    revealLinked(*application, 1.20);

    click(*application, svkapp::demo_ids::linkedTabBase + 1, 2.0);
    application->render(canvas, 2.06);
    application->render(canvas, 2.30);
    CHECK(linked->selectedPage() == 1);
    CHECK_NEAR(linked->pageProgress(), 1.0F, 0.001F);
    CHECK(application->setWebDocumentHeight(svkapp::demo_ids::linkedNewsWeb, 1600.0F));
    application->render(canvas, 2.31);
    CHECK(application->webComponents().size() == 2);
    CHECK(application->webComponents().front().viewId == svkapp::demo_ids::linkedNewsWeb);
    CHECK(application->webComponents().front().url == svkapp::demo::kSn2701RankUrl);
    CHECK(application->webComponents().front().html.empty());
    const auto webBounds = application->webComponents().front().bounds;
    const auto webFrame = application->findView(svkapp::demo_ids::linkedNewsWeb)->frame();
    CHECK_NEAR(webBounds.x, webFrame.x, 0.001F);
    CHECK_NEAR(webBounds.y, webFrame.y, 0.001F);
    CHECK_NEAR(webBounds.width, webFrame.width, 0.001F);
    CHECK_NEAR(webBounds.height, webFrame.height, 0.001F);

    pointer(*application, PointerAction::Down, 200.0F, 700.0F, 3.0);
    pointer(*application, PointerAction::Move, 200.0F, 600.0F, 3.016);
    application->render(canvas, 3.016);
    CHECK(application->webComponents().size() == 2);
    CHECK_NEAR(application->webComponents().front().bounds.height, webBounds.height, 0.001F);
    CHECK_NEAR(application->webComponents().front().bounds.y, webBounds.y, 0.001F);
    CHECK_NEAR(application->webComponents().front().clipBounds.bottom(), 780.0F, 0.001F);
    CHECK_NEAR(application->webComponents().front().scrollY, 100.0F, 0.001F);
    pointer(*application, PointerAction::Move, 200.0F, 450.0F, 3.032);
    CHECK_NEAR(linked->outerOffset(), 170.0F, 0.001F);
    application->render(canvas, 3.032);
    CHECK_NEAR(application->webComponents().front().scrollY, 250.0F, 0.001F);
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
    application->render(canvas, 4.032);
    CHECK(application->webComponents().size() == 2);
    CHECK_NEAR(application->webComponents().front().bounds.x, 160.0F, 0.001F);
    CHECK_NEAR(application->webComponents().front().clipBounds.width, 240.0F, 0.001F);
    const auto retainedScroll = application->webComponents().front().scrollY;
    pointer(*application, PointerAction::Up, 200.0F, 600.0F, 4.064);
    application->render(canvas, 4.30);
    CHECK(linked->selectedPage() == 0);
    CHECK_NEAR(linked->pageProgress(), 0.0F, 0.001F);
    CHECK(application->webComponents().size() == 2);
    CHECK(!application->webComponents().front().visible());

    pointer(*application, PointerAction::Down, 320.0F, 600.0F, 4.4);
    pointer(*application, PointerAction::Move, 160.0F, 600.0F, 4.432);
    application->render(canvas, 4.432);
    CHECK(application->webComponents().size() == 2);
    CHECK_NEAR(application->webComponents().front().bounds.x, 240.0F, 0.001F);
    CHECK_NEAR(application->webComponents().front().scrollY, retainedScroll, 0.001F);
    pointer(*application, PointerAction::Up, 160.0F, 600.0F, 4.464);
    application->render(canvas, 4.70);
    CHECK(linked->selectedPage() == 1);
    pointer(*application, PointerAction::Down, 320.0F, 600.0F, 4.75);
    pointer(*application, PointerAction::Move, 160.0F, 600.0F, 4.78);
    application->render(canvas, 4.78);
    CHECK(application->webComponents().size() == 2);
    CHECK_NEAR(application->webComponents().front().bounds.x, -160.0F, 0.001F);
    CHECK_NEAR(application->webComponents().front().clipBounds.x, 0.0F, 0.001F);
    CHECK_NEAR(application->webComponents().front().clipBounds.width, 240.0F, 0.001F);
    pointer(*application, PointerAction::Cancel, 160.0F, 600.0F, 4.81);
    application->render(canvas, 4.999);

    click(*application, svkapp::demo_ids::linkedMenu, 5.0);
    application->render(canvas, 5.30);
    CHECK_NEAR(linked->drawerProgress(), 1.0F, 0.001F);
    const auto& linkedRoot = application->findView(svkapp::demo_ids::linkedRoot)->frame();
    CHECK_NEAR(application->findView(svkapp::demo_ids::linkedTabBase)->frame().x,
               5.0F - linkedRoot.width * 0.34F * 0.20F, 0.001F);
    CHECK(application->handleBack());
    CHECK(application->activeScene()->name() == "linked");
    application->render(canvas, 5.60);
    CHECK_NEAR(linked->drawerProgress(), 0.0F, 0.001F);
    CHECK_NEAR(application->findView(svkapp::demo_ids::linkedTabBase)->frame().x, 5.0F, 0.001F);
    CHECK(application->handleBack());
    CHECK(application->activeScene()->name() == "home");
}

void testLinkedNativeListUsesScrollView() {
    auto application = makeApplication();
    Canvas canvas;
    click(*application, svkapp::demo_ids::homeLinked, 1.0);
    application->render(canvas, 1.10);
    revealLinked(*application, 1.20);
    const auto* firstCard = application->findView(3300);
    CHECK(firstCard != nullptr);
    const float initialY = firstCard->frame().y;
    pointer(*application, PointerAction::Down, 200.0F, 700.0F, 2.0);
    pointer(*application, PointerAction::Move, 200.0F, 600.0F, 2.05);
    application->render(canvas, 2.05);
    CHECK_NEAR(firstCard->frame().y, initialY - 100.0F, 0.001F);
    pointer(*application, PointerAction::Up, 200.0F, 600.0F, 2.20);
    application->render(canvas, 2.20);
    CHECK_NEAR(firstCard->frame().y, initialY - 100.0F, 0.001F);
}

void testHorizontalPagingDoesNotSkip() {
    auto application = makeApplication();
    Canvas canvas;
    click(*application, svkapp::demo_ids::homeLinked, 1.0);
    application->render(canvas, 1.10);
    revealLinked(*application, 1.20);
    auto* linked = dynamic_cast<svkapp::LinkedScene*>(application->activeScene());
    CHECK(linked != nullptr);

    pointer(*application, PointerAction::Down, 360.0F, 600.0F, 2.0);
    pointer(*application, PointerAction::Move, 40.0F, 600.0F, 2.016);
    pointer(*application, PointerAction::Up, 40.0F, 600.0F, 2.032);
    CHECK(linked->selectedPage() == 1);
    application->render(canvas, 2.30);
    CHECK_NEAR(linked->pageProgress(), 1.0F, 0.001F);

    click(*application, svkapp::demo_ids::linkedTabBase + 2, 3.0);
    application->render(canvas, 3.30);
    CHECK(linked->selectedPage() == 2);
    pointer(*application, PointerAction::Down, 40.0F, 600.0F, 4.0);
    pointer(*application, PointerAction::Move, 360.0F, 600.0F, 4.016);
    pointer(*application, PointerAction::Up, 360.0F, 600.0F, 4.032);
    CHECK(linked->selectedPage() == 1);
    application->render(canvas, 4.30);
    CHECK_NEAR(linked->pageProgress(), 1.0F, 0.001F);
}

void testWebSourceSwitching() {
    svk::WebView web(1, "<p>本地内容</p>");
    web.layout({0.0F, 0.0F, 320.0F, 480.0F});
    std::vector<svk::WebComponentDescriptor> components;
    web.collectWebComponents(components, web.frame());
    CHECK(components.size() == 1);
    CHECK(components.front().html == "<p>本地内容</p>");
    CHECK(components.front().url.empty());

    web.setUrl(svkapp::demo::kSn2701RankUrl);
    components.clear();
    web.collectWebComponents(components, web.frame());
    CHECK(components.front().html.empty());
    CHECK(components.front().url == svkapp::demo::kSn2701RankUrl);

    web.setHtml("<p>恢复本地</p>");
    components.clear();
    web.collectWebComponents(components, web.frame());
    CHECK(components.front().html == "<p>恢复本地</p>");
    CHECK(components.front().url.empty());
}

void testWebComponentVisibility() {
    auto application = makeApplication();
    click(*application, svkapp::demo_ids::homeLinked, 1.0);
    Canvas canvas;
    application->render(canvas, 1.10);
    CHECK(application->webComponents().size() == 2);
    CHECK(!application->webComponents()[0].visible());
    CHECK(!application->webComponents()[1].visible());
    revealLinked(*application, 1.20);

    click(*application, svkapp::demo_ids::linkedTabBase + 1, 2.0);
    application->render(canvas, 2.30);
    CHECK(application->webComponents().size() == 2);
    CHECK(application->webComponents()[0].visible());
    CHECK(!application->webComponents()[1].visible());
    CHECK(application->setWebDocumentHeight(svkapp::demo_ids::linkedNewsWeb, 1600.0F));
    application->render(canvas, 2.31);

    Canvas overlay;
    application->render(canvas, 2.31, &overlay);
    const auto webOnlyCommands = overlay.commands().size();
    CHECK(webOnlyCommands > 0);
    click(*application, svkapp::demo_ids::linkedMenu, 3.0);
    application->render(canvas, 3.30, &overlay);
    CHECK(application->webComponents().size() == 2);
    CHECK(overlay.commands().size() > webOnlyCommands);
    CHECK(application->handleBack());
    application->render(canvas, 3.60, &overlay);
    CHECK(application->webComponents().size() == 2);
    CHECK(overlay.commands().size() == webOnlyCommands);

    click(*application, svkapp::demo_ids::linkedTabBase + 2, 3.80);
    application->render(canvas, 4.10);
    CHECK(application->webComponents().size() == 2);
    CHECK(!application->webComponents()[0].visible());
    CHECK(application->webComponents()[1].visible());
    CHECK(application->webComponents()[1].html.find("自选 WebView") != std::string::npos);

    CHECK(application->handleBack());
    application->render(canvas, 4.50);
    CHECK(application->activeScene()->name() == "home");
    CHECK(application->webComponents().empty());
}

void testReusableWebComponentLayout() {
    svk::ViewGroup root(1);
    root.layout({0.0F, 0.0F, 400.0F, 800.0F});
    auto viewport = std::make_unique<svk::ViewGroup>(2);
    auto* parent = viewport.get();
    root.addChild(std::move(viewport));
    parent->layout({25.0F, 220.0F, 350.0F, 500.0F});

    auto document = std::make_unique<svk::WebView>(3, "<p>固定长度的本地内容</p>");
    document->layout({100.0F, 190.0F, 350.0F, 540.0F});
    document->setDocumentHeight(1200.0F);
    document->setScrollOffset(900.0F);
    document->setBackground(svk::Color::rgba(10, 20, 30));
    parent->addChild(std::move(document));

    auto native = std::make_unique<svk::WebView>(4, "<p>由系统 Web 排版的内容</p>");
    native->layout({40.0F, 250.0F, 180.0F, 200.0F});
    native->setScrollOffset(45.0F);
    parent->addChild(std::move(native));

    std::vector<svk::WebComponentDescriptor> components;
    root.collectWebComponents(components, root.frame());
    CHECK(components.size() == 2);
    CHECK(components[0].viewId == 3);
    CHECK(components[1].viewId == 4);
    CHECK(components[0].visible());
    CHECK_NEAR(components[0].renderBounds().top(), -470.0F, 0.001F);
    CHECK_NEAR(components[0].renderBounds().height, 1200.0F, 0.001F);
    CHECK_NEAR(components[0].clipBounds.top(), 220.0F, 0.001F);
    CHECK_NEAR(components[0].clipBounds.right(), 375.0F, 0.001F);
    CHECK_NEAR(components[0].nativeScrollY(), 0.0F, 0.001F);
    CHECK(components[0].background == svk::Color::rgba(10, 20, 30).value);
    CHECK_NEAR(components[1].renderBounds().top(), 250.0F, 0.001F);
    CHECK_NEAR(components[1].nativeScrollY(), 45.0F, 0.001F);

    parent->setVisible(false);
    components.clear();
    root.collectWebComponents(components, root.frame());
    CHECK(components.size() == 2);
    CHECK(!components[0].visible());
    CHECK(!components[1].visible());
}

void testWebScrollReversalAndFling() {
    auto application = makeApplication();
    Canvas canvas;
    Canvas overlay;
    click(*application, svkapp::demo_ids::homeLinked, 1.0);
    application->render(canvas, 1.10);
    revealLinked(*application, 1.20);
    click(*application, svkapp::demo_ids::linkedTabBase + 1, 2.0);
    application->render(canvas, 2.30);
    CHECK(application->setWebDocumentHeight(svkapp::demo_ids::linkedNewsWeb, 1600.0F));
    bool scrollOnly = true;
    application->render(canvas, 2.31, &overlay, &scrollOnly);
    CHECK(!scrollOnly);
    for (const auto& command : canvas.commands()) {
        const auto* label = std::get_if<svk::DrawText>(&command);
        CHECK(label == nullptr || label->text.find("本地条目") == std::string::npos);
    }

    pointer(*application, PointerAction::Down, 200.0F, 730.0F, 3.0);
    pointer(*application, PointerAction::Move, 200.0F, 180.0F, 3.2);
    pointer(*application, PointerAction::Up, 200.0F, 180.0F, 3.4);
    CHECK(!application->render(canvas, 3.45));

    pointer(*application, PointerAction::Down, 200.0F, 730.0F, 4.0);
    pointer(*application, PointerAction::Move, 200.0F, 60.0F, 4.2);
    application->render(canvas, 4.2, &overlay, &scrollOnly);
    CHECK(scrollOnly);
    CHECK(application->webComponents().size() == 2);
    const float bottom = application->webComponents().front().scrollY;
    CHECK_NEAR(bottom, 950.0F, 0.001F);
    CHECK(!overlay.commands().empty());

    pointer(*application, PointerAction::Move, 200.0F, 95.0F, 4.23);
    application->render(canvas, 4.23, &overlay, &scrollOnly);
    CHECK(scrollOnly);
    CHECK_NEAR(application->webComponents().front().scrollY, bottom - 35.0F, 0.001F);
    CHECK(!overlay.commands().empty());
    pointer(*application, PointerAction::Up, 200.0F, 95.0F, 4.24);
    CHECK(application->render(canvas, 4.24));
    for (int frame = 1; frame <= 15; ++frame) {
        CHECK(application->render(canvas, 4.24 + frame / 60.0));
    }
    CHECK(application->webComponents().front().scrollY < bottom - 120.0F);

    // 快滑跨过正文起点后 Header 重新参与布局，不能继续使用上一帧几何。
    pointer(*application, PointerAction::Down, 200, 180, 5.0);
    pointer(*application, PointerAction::Move, 200, 1300, 5.02);
    application->render(canvas, 5.02, &overlay, &scrollOnly);
    CHECK(!scrollOnly);
    CHECK_NEAR(application->webComponents().front().scrollY, 0.0F, 0.001F);
    CHECK_NEAR(application->webComponents().front().bounds.y, 300.0F, 0.001F);
    pointer(*application, PointerAction::Cancel, 200, 1300, 5.03);
}

void testWebGestureOwnership() {
    using svk::GestureOwner;
    using svk::WebHit;
    auto application = makeApplication();
    Canvas canvas;
    click(*application, svkapp::demo_ids::homeLinked, 1.0);
    application->render(canvas, 1.1);
    revealLinked(*application, 1.2);
    click(*application, svkapp::demo_ids::linkedTabBase + 1, 2.0);
    application->render(canvas, 2.3);
    auto* linked = dynamic_cast<svkapp::LinkedScene*>(application->activeScene());
    CHECK(linked != nullptr);
    CHECK(application->setWebDocumentHeight(svkapp::demo_ids::linkedNewsWeb, 1600.0F));
    application->render(canvas, 2.4);
    auto send = [&](PointerAction action, float x, float y, double time, WebHit hit = WebHit::Unknown) {
        return application->dispatchWebPointer({action, 7, {x, y}, time}, hit);
    };

    CHECK(send(PointerAction::Down, 220, 440, 3.0) == GestureOwner::Pending);
    CHECK(send(PointerAction::Move, 215, 447, 3.01, WebHit::Content) == GestureOwner::Pending);
    CHECK(send(PointerAction::Up, 215, 447, 3.03) == GestureOwner::Web);

    // 首次横移早于网页命中回调。后续即使竖向位移更大，整段依旧留给图表。
    CHECK(send(PointerAction::Down, 220, 440, 4.0) == GestureOwner::Pending);
    CHECK(send(PointerAction::Move, 205, 442, 4.01) == GestureOwner::Pending);
    CHECK(send(PointerAction::Move, 200, 500, 4.02, WebHit::Horizontal) == GestureOwner::Web);
    CHECK(send(PointerAction::Move, 50, 220, 4.03, WebHit::Content) == GestureOwner::Web);
    CHECK(send(PointerAction::Up, 50, 220, 4.04) == GestureOwner::Web);
    CHECK(!application->render(canvas, 4.3));
    CHECK_NEAR(linked->pageProgress(), 1.0F, 0.001F);
    CHECK_NEAR(linked->outerOffset(), 170.0F, 0.001F);
    CHECK_NEAR(application->webComponents()[0].scrollY, 0.0F, 0.001F);

    // 在移动的 Web 上分帧拖动，跨越 Header 边界的余量只消费一次，反向没有空程。
    CHECK(send(PointerAction::Down, 220, 440, 5.0) == GestureOwner::Pending);
    CHECK(send(PointerAction::Move, 220, 470, 5.05) == GestureOwner::Scene);
    application->render(canvas, 5.05);
    CHECK_NEAR(linked->outerOffset(), 140.0F, 0.001F);
    CHECK(send(PointerAction::Move, 100, 500, 5.10, WebHit::Horizontal) == GestureOwner::Scene);
    application->render(canvas, 5.10);
    CHECK_NEAR(linked->outerOffset(), 110.0F, 0.001F);
    CHECK_NEAR(linked->pageProgress(), 1.0F, 0.001F);
    CHECK(send(PointerAction::Move, 100, 400, 5.15) == GestureOwner::Scene);
    application->render(canvas, 5.15);
    CHECK_NEAR(application->webComponents()[0].scrollY, 40.0F, 0.001F);
    CHECK(send(PointerAction::Move, 100, 450, 5.20) == GestureOwner::Scene);
    CHECK(send(PointerAction::Cancel, 100, 450, 5.21) == GestureOwner::Scene);
    CHECK(!application->render(canvas, 5.5));
    CHECK_NEAR(application->webComponents()[0].scrollY, 0.0F, 0.001F);
    CHECK_NEAR(linked->outerOffset(), 160.0F, 0.001F);

    CHECK(send(PointerAction::Down, 300, 450, 5.6) == GestureOwner::Pending);
    application->onPause();
    application->onResume();
    CHECK(send(PointerAction::Move, 50, 450, 5.7, WebHit::Content) == GestureOwner::Web);
    CHECK(send(PointerAction::Up, 50, 450, 5.8) == GestureOwner::Web);
    CHECK_NEAR(linked->pageProgress(), 1.0F, 0.001F);

    CHECK(send(PointerAction::Down, 300, 450, 6.0) == GestureOwner::Pending);
    CHECK(send(PointerAction::Move, 240, 450, 6.05, WebHit::Content) == GestureOwner::Scene);
    CHECK_NEAR(linked->pageProgress(), 1.15F, 0.001F);
    CHECK(send(PointerAction::Move, 70, 720, 6.10, WebHit::Horizontal) == GestureOwner::Scene);
    CHECK(send(PointerAction::Up, 70, 720, 6.15) == GestureOwner::Scene);
    application->render(canvas, 6.5);
    CHECK(linked->selectedPage() == 2);
    CHECK_NEAR(linked->outerOffset(), 160.0F, 0.001F);
}

void testRemoteWebContentHeight() {
    svk::WebView remote(1, svk::WebUrl{"https://example.com"});
    remote.layout({10.0F, 20.0F, 300.0F, 500.0F});
    remote.setDocumentHeight(1200.0F);
    remote.setScrollOffset(900.0F);
    std::vector<svk::WebComponentDescriptor> components;
    remote.collectWebComponents(components, remote.frame());
    CHECK(components.size() == 1);
    CHECK(!components.front().usesDocumentTranslation());
    CHECK_NEAR(components.front().documentHeight, 1200.0F, 0.001F);
    CHECK_NEAR(components.front().scrollY, 700.0F, 0.001F);
    CHECK_NEAR(components.front().nativeScrollY(), 700.0F, 0.001F);
    CHECK_NEAR(components.front().renderBounds().y, 20.0F, 0.001F);
    CHECK_NEAR(components.front().renderBounds().height, 500.0F, 0.001F);

    auto application = makeApplication();
    Canvas canvas;
    click(*application, svkapp::demo_ids::homeLinked, 1.0);
    application->render(canvas, 1.10);
    revealLinked(*application, 1.20);
    click(*application, svkapp::demo_ids::linkedTabBase + 1, 2.0);
    application->render(canvas, 2.30);
    auto* news = dynamic_cast<svk::WebView*>(application->findView(svkapp::demo_ids::linkedNewsWeb));
    CHECK(news != nullptr);
    CHECK_NEAR(news->documentHeight(), 0.0F, 0.001F);
    CHECK(application->webComponents().front().inputMode == svk::WebInputMode::Coordinated);
    CHECK(!application->setWebDocumentHeight(999999, 1200.0F));
    CHECK(!application->setWebDocumentHeight(svkapp::demo_ids::linkedNewsWeb, NAN));

    CHECK(application->setWebDocumentHeight(svkapp::demo_ids::linkedNewsWeb, 1200.0F));
    application->render(canvas, 2.31);
    pointer(*application, PointerAction::Down, 200.0F, 700.0F, 3.0);
    pointer(*application, PointerAction::Move, 200.0F, 100.0F, 3.2);
    pointer(*application, PointerAction::Up, 200.0F, 100.0F, 3.4);
    application->render(canvas, 3.4);
    CHECK_NEAR(application->webComponents().front().scrollY, 550.0F, 0.001F);
    CHECK_NEAR(application->webComponents().front().nativeScrollY(), 550.0F, 0.001F);

    CHECK(application->setWebDocumentHeight(svkapp::demo_ids::linkedNewsWeb, 900.0F));
    application->render(canvas, 3.5);
    CHECK_NEAR(application->webComponents().front().scrollY, 250.0F, 0.001F);
    CHECK_NEAR(application->webComponents().front().renderBounds().height, 650.0F, 0.001F);

    // 恢复时先收到一屏高的占位文档，再异步排出完整正文。
    application->onPause();
    application->onResume();
    CHECK(application->setWebDocumentHeight(svkapp::demo_ids::linkedNewsWeb, 650.0F));
    application->render(canvas, 4.0);
    CHECK_NEAR(application->webComponents().front().scrollY, 0.0F, 0.001F);
    CHECK(application->setWebDocumentHeight(svkapp::demo_ids::linkedNewsWeb, 900.0F));
    application->render(canvas, 6.0);
    CHECK_NEAR(application->webComponents().front().scrollY, 250.0F, 0.001F);
    pointer(*application, PointerAction::Down, 200, 450, 6.1);
    pointer(*application, PointerAction::Move, 200, 530, 6.2);
    pointer(*application, PointerAction::Up, 200, 530, 6.4);
    CHECK(application->setWebDocumentHeight(svkapp::demo_ids::linkedNewsWeb, 1200.0F));
    application->render(canvas, 6.5);
    CHECK_NEAR(application->webComponents().front().scrollY, 170.0F, 0.001F);
}

void testDualWebNavigationAndLayout() {
    auto application = makeApplication();
    Canvas canvas;
    click(*application, svkapp::demo_ids::homeLinked, 1.0);
    const auto linkedRoute = application->currentRouteId();
    application->render(canvas, 1.10);
    click(*application, svkapp::demo_ids::linkedMenu, 2.0);
    application->render(canvas, 2.30);

    const auto linkedFrame = application->findView(svkapp::demo_ids::linkedRoot)->frame();
    const float density = application->density();
    const float drawerWidth = linkedFrame.width * 0.34F;
    const svk::Point firstMenuItem{
        linkedFrame.right() - drawerWidth * 0.5F,
        linkedFrame.y + (60.0F + 82.0F + 23.0F) * density,
    };
    pointer(*application, PointerAction::Down, firstMenuItem.x, firstMenuItem.y, 2.50);
    pointer(*application, PointerAction::Move, firstMenuItem.x, firstMenuItem.y + 58.0F * density, 2.52);
    pointer(*application, PointerAction::Up, firstMenuItem.x, firstMenuItem.y + 58.0F * density, 2.54);
    CHECK(application->activeScene()->name() == "linked");
    pointer(*application, PointerAction::Down, firstMenuItem.x, firstMenuItem.y, 3.0);
    pointer(*application, PointerAction::Up, firstMenuItem.x, firstMenuItem.y, 3.04);
    CHECK(application->activeScene()->name() == "dual_web");
    CHECK(application->routeCount() == 3);
    CHECK(application->transitionPreparing());
    settleWithPlatform(*application, 3.10);
    CHECK(!application->transitioning());
    application->render(canvas, 3.40);

    const auto* left = application->findView(svkapp::demo_ids::dualWebLeft);
    const auto* back = application->findView(svkapp::demo_ids::dualWebBack);
    const auto* title = application->findView(svkapp::demo_ids::dualWebTitle);
    CHECK(left != nullptr);
    CHECK(back != nullptr);
    CHECK(title != nullptr);
    CHECK(text(*application, svkapp::demo_ids::dualWebTitle) == "线上 WebView");
    CHECK_NEAR(title->frame().bottom(), left->frame().y, 0.001F);
    CHECK(back->frame().bottom() <= left->frame().y);
    CHECK_NEAR(left->frame().y, 80.0F, 0.001F);
    CHECK_NEAR(left->frame().height, 700.0F, 0.001F);
    CHECK_NEAR(left->frame().width, 400.0F, 0.001F);
    CHECK_NEAR(left->frame().right(), 400.0F, 0.001F);

    CHECK(application->webComponents().size() == 3);
    CHECK(application->webComponents()[0].viewId == svkapp::demo_ids::dualWebLeft);
    CHECK(application->webComponents()[0].inputMode == svk::WebInputMode::Native);
    CHECK(application->webComponents()[0].visible());
    CHECK(application->webComponents()[0].url == svkapp::demo::kSn2701RankUrl);
    CHECK(application->webComponents()[0].html.empty());
    CHECK(!application->webComponents()[1].visible());
    CHECK(!application->webComponents()[2].visible());
    CHECK(application->webComponents()[1].routeId == linkedRoute);

    click(*application, svkapp::demo_ids::dualWebBack, 4.0);
    CHECK(application->activeScene()->name() == "linked");
    CHECK(application->routeCount() == 2);
    application->render(canvas, 4.10);
    auto* linked = dynamic_cast<svkapp::LinkedScene*>(application->activeScene());
    CHECK(linked != nullptr);
    CHECK_NEAR(linked->drawerProgress(), 1.0F, 0.001F);
    CHECK(application->webComponents().size() == 2);
    CHECK(application->webComponents()[0].inputMode == svk::WebInputMode::Scene);
    CHECK(application->webComponents()[0].viewId == svkapp::demo_ids::linkedNewsWeb);
    CHECK(application->webComponents()[1].viewId == svkapp::demo_ids::linkedFavoritesWeb);

    pointer(*application, PointerAction::Down, firstMenuItem.x, firstMenuItem.y, 5.0);
    pointer(*application, PointerAction::Up, firstMenuItem.x, firstMenuItem.y, 5.04);
    CHECK(application->activeScene()->name() == "dual_web");
    application->render(canvas, 5.10);
    CHECK(application->handleBack());
    CHECK(application->activeScene()->name() == "linked");
    CHECK(application->routeCount() == 2);
}

void testReplaceWebTransition() {
    auto application = makeApplication();
    Canvas canvas;
    click(*application, svkapp::demo_ids::homeLinked, 1.0);
    application->render(canvas, 1.10);
    const auto replacedRoute = application->currentRouteId();
    application->replaceScene(std::make_unique<svkapp::DualWebScene>(application->density()));
    application->render(canvas, 2.0);
    CHECK(application->routeCount() == 2);
    CHECK(application->transitionPreparing());
    const auto incomingRoute = application->currentRouteId();
    CHECK(incomingRoute != replacedRoute);
    CHECK(application->notifyPlatformPrepared(incomingRoute));
    application->render(canvas, 2.01);
    application->render(canvas, 2.31);
    CHECK(!application->transitioning());
    CHECK(application->activeScene()->name() == "dual_web");
    CHECK(application->webComponents().size() == 1);
    for (const auto& component : application->webComponents()) {
        CHECK(component.routeId == incomingRoute);
    }
    CHECK(application->handleBack());
    application->render(canvas, 3.0);
    application->render(canvas, 3.3);
    CHECK(application->routeCount() == 1);
    CHECK(application->webComponents().empty());
}

void testWebTransitionRouteIdentity() {
    auto application = makeApplication();
    Canvas canvas;
    dispatchClick(*application, svkapp::demo_ids::homeLinked, 1.0);
    application->render(canvas, 1.30);
    const auto linkedRoute = application->currentRouteId();

    click(*application, svkapp::demo_ids::linkedMenu, 2.0);
    application->render(canvas, 2.30);
    const auto linkedFrame = application->findView(svkapp::demo_ids::linkedRoot)->frame();
    const float density = application->density();
    const float drawerWidth = linkedFrame.width * 0.34F;
    const svk::Point firstMenuItem{
        linkedFrame.right() - drawerWidth * 0.5F,
        linkedFrame.y + (60.0F + 82.0F + 23.0F) * density,
    };
    pointer(*application, PointerAction::Down, firstMenuItem.x, firstMenuItem.y, 3.0);
    pointer(*application, PointerAction::Up, firstMenuItem.x, firstMenuItem.y, 3.04);
    CHECK(application->activeScene()->name() == "dual_web");
    const auto dualRoute = application->currentRouteId();
    CHECK(dualRoute != linkedRoute);
    CHECK(application->transitionPreparing());

    application->render(canvas, 3.06);
    CHECK(application->transitionPreparing());
    bool preloadedLeft = false;
    for (const auto& component : application->webComponents()) {
        if (component.routeId != dualRoute) continue;
        if (component.viewId == svkapp::demo_ids::dualWebLeft) {
            preloadedLeft = component.preload;
            CHECK_NEAR(component.bounds.x, 0.0F, 0.001F);
        }
    }
    CHECK(preloadedLeft);
    CHECK(application->notifyPlatformPrepared(dualRoute));
    application->render(canvas, 3.10);
    CHECK(application->setWebDocumentHeight(dualRoute, svkapp::demo_ids::dualWebLeft, 1700.0F));
    CHECK(application->setWebDocumentHeight(linkedRoute, svkapp::demo_ids::linkedNewsWeb, 1600.0F));
    CHECK(!application->setWebDocumentHeight(linkedRoute, svkapp::demo_ids::dualWebLeft, 1700.0F));
    application->render(canvas, 3.22);
    CHECK(application->transitioning());
    CHECK(application->webComponents().size() == 3);
    size_t linkedComponents = 0;
    size_t dualComponents = 0;
    for (const auto& component : application->webComponents()) {
        CHECK(!component.inputEnabled);
        if (component.routeId == linkedRoute) ++linkedComponents;
        if (component.routeId == dualRoute) {
            ++dualComponents;
            if (component.viewId == svkapp::demo_ids::dualWebLeft) {
                CHECK(component.inputMode == svk::WebInputMode::Native);
                CHECK(!component.preload);
                CHECK_NEAR(component.bounds.x, 50.0F, 0.001F);
            }
        }
    }
    CHECK(linkedComponents == 2);
    CHECK(dualComponents == 1);

    application->render(canvas, 3.40);
    CHECK(!application->transitioning());
    CHECK(application->webComponents().size() == 3);
    size_t activeDual = 0;
    size_t retainedLinked = 0;
    for (const auto& component : application->webComponents()) {
        if (component.routeId == dualRoute) {
            ++activeDual;
            CHECK(component.visible());
            CHECK(component.inputEnabled);
            CHECK(component.inputMode == svk::WebInputMode::Native);
        } else {
            CHECK(component.routeId == linkedRoute);
            ++retainedLinked;
            CHECK(!component.visible());
            CHECK(!component.inputEnabled);
        }
    }
    CHECK(activeDual == 1);
    CHECK(retainedLinked == 2);
    CHECK(application->setWebDocumentHeight(linkedRoute, svkapp::demo_ids::linkedNewsWeb, 1800.0F));

    dispatchClick(*application, svkapp::demo_ids::dualWebBack, 4.0);
    application->render(canvas, 4.16);
    CHECK(application->transitioning());
    CHECK(application->webComponents().size() == 3);
    for (const auto& component : application->webComponents()) {
        if (component.routeId == dualRoute && component.viewId == svkapp::demo_ids::dualWebLeft) {
            CHECK_NEAR(component.bounds.x, 350.0F, 0.001F);
        }
    }
    application->render(canvas, 4.40);
    CHECK(!application->transitioning());
    CHECK(application->webComponents().size() == 2);
    for (const auto& component : application->webComponents()) CHECK(component.routeId == linkedRoute);
    CHECK(!application->setWebDocumentHeight(dualRoute, svkapp::demo_ids::dualWebLeft, 1800.0F));
}

void testWebPreloadHandshake() {
    auto application = makeApplication();
    Canvas canvas;
    click(*application, svkapp::demo_ids::homeLinked, 1.0);
    application->render(canvas, 1.10);
    click(*application, svkapp::demo_ids::linkedMenu, 2.0);
    application->render(canvas, 2.30);
    const auto frame = application->findView(svkapp::demo_ids::linkedRoot)->frame();
    const float density = application->density();
    const svk::Point firstMenuItem{
        frame.right() - frame.width * 0.34F * 0.5F,
        frame.y + (60.0F + 82.0F + 23.0F) * density,
    };
    pointer(*application, PointerAction::Down, firstMenuItem.x, firstMenuItem.y, 3.0);
    pointer(*application, PointerAction::Up, firstMenuItem.x, firstMenuItem.y, 3.04);
    const auto dualRoute = application->currentRouteId();
    CHECK(application->transitionPreparing());

    application->render(canvas, 3.08);
    CHECK(application->transitionPreparing());
    CHECK_NEAR(application->transitionProgress(), 0.0F, 0.001F);
    size_t preloads = 0;
    for (const auto& component : application->webComponents()) {
        if (component.routeId != dualRoute) continue;
        if (component.preload) {
            ++preloads;
            CHECK(component.visible());
            CHECK(!component.inputEnabled);
        }
    }
    CHECK(preloads == 1);
    CHECK(!application->notifyPlatformPrepared(dualRoute + 100));
    application->render(canvas, 3.20);
    CHECK(application->transitionPreparing());
    CHECK_NEAR(application->transitionProgress(), 0.0F, 0.001F);

    CHECK(application->notifyPlatformPrepared(dualRoute));
    application->render(canvas, 3.22);
    CHECK(application->transitioning());
    CHECK(!application->transitionPreparing());
    CHECK_NEAR(application->transitionProgress(), 0.0F, 0.001F);
    for (const auto& component : application->webComponents()) CHECK(!component.preload);
    application->render(canvas, 3.34);
    CHECK(application->transitioning());
    CHECK(application->transitionProgress() > 0.0F);
    application->render(canvas, 3.60);
    CHECK(!application->transitioning());

    // 无宿主确认时由有界超时跳过准备，不能卡死导航。
    dispatchClick(*application, svkapp::demo_ids::dualWebBack, 4.0);
    application->render(canvas, 4.40);
    pointer(*application, PointerAction::Down, firstMenuItem.x, firstMenuItem.y, 5.0);
    pointer(*application, PointerAction::Up, firstMenuItem.x, firstMenuItem.y, 5.04);
    application->render(canvas, 5.10);
    CHECK(application->transitionPreparing());
    application->render(canvas, 5.40);
    CHECK(application->transitioning());
    CHECK(!application->transitionPreparing());
    CHECK_NEAR(application->transitionProgress(), 0.0F, 0.001F);
    application->render(canvas, 5.70);
    CHECK(!application->transitioning());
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
        {"Dynamic ViewTree cancels input and removes Web", testDynamicViewTreeCancelsInputAndRemovesWeb},
        {"Text measurement injection", testTextMeasurementInjection},
        {"Replace navigation", testReplaceNavigation},
        {"Column layout", testColumnLayout},
        {"Row layout", testRowLayout},
        {"Pager model", testPagerModel},
        {"Scroll and fling models", testScrollAndFlingModels},
        {"Scroll and List views", testScrollAndListViews},
        {"Pager view and gesture interception", testPagerViewAndGestureInterception},
        {"Pager view platform preload", testPagerViewPlatformPreload},
        {"Drawer view", testDrawerView},
        {"Drawer frame requests", testDrawerFrameRequests},
        {"Button cancel and multi pointer", testButtonCancelAndMultiPointer},
        {"Navigation and state restore", testNavigationAndStateRestore},
        {"Transition frames and input gate", testTransitionFramesAndInputGate},
        {"Transition lifecycle and interruption", testTransitionLifecycleAndInterruption},
        {"Linked initial Tab click", testLinkedInitialTabClick},
        {"Linked paging scroll and drawer", testLinkedPagingScrollAndDrawer},
        {"Linked native List uses ScrollView", testLinkedNativeListUsesScrollView},
        {"Horizontal paging does not skip", testHorizontalPagingDoesNotSkip},
        {"Web source switching", testWebSourceSwitching},
        {"Web component visibility", testWebComponentVisibility},
        {"Reusable Web component layout", testReusableWebComponentLayout},
        {"Web scroll reversal and fling", testWebScrollReversalAndFling},
        {"Web gesture ownership", testWebGestureOwnership},
        {"Remote Web content height", testRemoteWebContentHeight},
        {"Dual Web navigation and layout", testDualWebNavigationAndLayout},
        {"Replace Web transition", testReplaceWebTransition},
        {"Web transition Route identity", testWebTransitionRouteIdentity},
        {"Web preload handshake", testWebPreloadHandshake},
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
