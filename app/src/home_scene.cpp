#include "home_scene.h"

#include "demo_controls.h"
#include "demo_ids.h"
#include "detail_scene.h"
#include "linked_scene.h"

namespace {

// 首页的逻辑像素设计规格集中在这里；构造器只表达页面层级、样式角色和导航行为。
struct HomeLayout {
    svk::Insets pagePadding;
    float sectionSpacing;
    float titleTextSize;
    float titleHeight;
    float subtitleTextSize;
    float subtitleHeight;
    float statusTextSize;
    float statusHeight;
    float footerTextSize;
    float footerHeight;
};

HomeLayout makeHomeLayout() {
    HomeLayout layout;
    layout.pagePadding = svk::Insets{24.0F, 28.0F, 24.0F, 24.0F};
    layout.sectionSpacing = 14.0F;
    layout.titleTextSize = 30.0F;
    layout.titleHeight = 48.0F;
    layout.subtitleTextSize = 16.0F;
    layout.subtitleHeight = 36.0F;
    layout.statusTextSize = 20.0F;
    layout.statusHeight = 48.0F;
    layout.footerTextSize = 14.0F;
    layout.footerHeight = 36.0F;
    return layout;
}

svk::Insets toPhysical(svk::Insets value, float density) {
    return svk::Insets{value.left * density, value.top * density,
                       value.right * density, value.bottom * density};
}

} // namespace

namespace svkapp {

HomeScene::HomeScene(float density)
    : Scene("home"), root_(demo_ids::homeRoot), density_(density) {
    using namespace svkapp::demo;
    const auto layout = makeHomeLayout();

    root_.layoutParams().width = svk::Dimension::matchParent();
    root_.layoutParams().height = svk::Dimension::matchParent();
    root_.setPadding(toPhysical(layout.pagePadding, density));
    root_.setSpacing(layout.sectionSpacing * density);
    root_.setBackground(svk::Color::rgba(246, 248, 253));

    auto title = makeLabel(demo_ids::homeTitle, "SVKApp 自绘首页",
                           density, layout.titleTextSize, layout.titleHeight);
    title->setBold(true);
    root_.addChild(std::move(title));
    auto subtitle = makeLabel(demo_ids::homeSubtitle, "同一套 C++ 页面与导航",
                              density, layout.subtitleTextSize, layout.subtitleHeight);
    subtitle->setTextColor(svk::Color::rgba(86, 94, 110));
    root_.addChild(std::move(subtitle));

    status_ = static_cast<svk::TextView*>(&root_.addChild(
        makeLabel(demo_ids::homeStatus, "本地状态：0", density, layout.statusTextSize, layout.statusHeight)));
    status_->setTextColor(svk::Color::rgba(30, 105, 78));

    auto increment = makeButton(demo_ids::homeIncrement, "本地状态 +1", density);
    increment->setBackground(svk::Color::rgba(42, 125, 94));
    increment->setOnClick([this] {
        ++count_;
        status_->setText("本地状态：" + std::to_string(count_));
    });
    root_.addChild(std::move(increment));

    auto detail = makeButton(demo_ids::homeDetail, "进入自绘详情", density);
    detail->setOnClick([this] { navigateTo<DetailScene>(density_); });
    root_.addChild(std::move(detail));

    auto linked = makeButton(demo_ids::homeLinked, "进入多视图联动", density);
    linked->setBackground(svk::Color::rgba(107, 75, 164));
    linked->setOnClick([this] { navigateTo<LinkedScene>(density_); });
    root_.addChild(std::move(linked));

    root_.addChild(makeSpacer(demo_ids::homeSpacer));
    auto footer = makeLabel(demo_ids::homeFooter, "A/B/C · C++ 点击与导航",
                            density, layout.footerTextSize, layout.footerHeight);
    footer->setTextAlign(svk::TextAlign::Center);
    footer->setTextColor(svk::Color::rgba(105, 111, 124));
    root_.addChild(std::move(footer));
    attachRoot(root_);
}

} // namespace svkapp
