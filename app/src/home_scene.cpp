#include "home_scene.h"

#include "demo_controls.h"
#include "demo_ids.h"
#include "detail_scene.h"
#include "linked_scene.h"

namespace svkapp {

HomeScene::HomeScene(float density)
    : Scene("home"), root_(demo_ids::homeRoot), density_(density) {
    using namespace svkapp::demo;

    root_.layoutParams().width = svk::Dimension::matchParent();
    root_.layoutParams().height = svk::Dimension::matchParent();
    root_.setPadding(svk::Insets{24.0F * density, 28.0F * density, 24.0F * density, 24.0F * density});
    root_.setSpacing(14.0F * density);
    root_.setBackground(svk::Color::rgba(246, 248, 253));

    auto title = makeLabel(1010, "SVKApp 自绘首页", density, 30.0F, 48.0F);
    title->setBold(true);
    root_.addChild(std::move(title));
    auto subtitle = makeLabel(1011, "同一套 C++ 页面与导航", density, 16.0F, 36.0F);
    subtitle->setTextColor(svk::Color::rgba(86, 94, 110));
    root_.addChild(std::move(subtitle));

    status_ = static_cast<svk::TextView*>(&root_.addChild(
        makeLabel(demo_ids::homeStatus, "本地状态：0", density, 20.0F, 48.0F)));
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

    root_.addChild(makeSpacer(1012));
    auto footer = makeLabel(1013, "A/B/C · C++ 点击与导航", density, 14.0F, 36.0F);
    footer->setTextAlign(svk::TextAlign::Center);
    footer->setTextColor(svk::Color::rgba(105, 111, 124));
    root_.addChild(std::move(footer));
    attachRoot(root_);
}

} // namespace svkapp
