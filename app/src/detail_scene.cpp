#include "detail_scene.h"

#include "demo_controls.h"
#include "demo_ids.h"

namespace svkapp {

DetailScene::DetailScene(float density) : Scene("detail"), root_(demo_ids::detailRoot) {
    using namespace svkapp::demo;

    root_.layoutParams().width = svk::Dimension::matchParent();
    root_.layoutParams().height = svk::Dimension::matchParent();
    root_.setPadding(svk::Insets{24.0F * density, 28.0F * density, 24.0F * density, 24.0F * density});
    root_.setSpacing(16.0F * density);
    root_.setBackground(svk::Color::rgba(250, 249, 255));

    auto title = makeLabel(demo_ids::detailTitle, "自绘详情 B", density, 30.0F, 52.0F);
    title->setBold(true);
    root_.addChild(std::move(title));
    auto body = makeLabel(demo_ids::detailBody, "共享 C++ 页面；返回后首页状态保留。", density, 17.0F, 84.0F);
    body->setTextColor(svk::Color::rgba(86, 80, 110));
    root_.addChild(std::move(body));
    root_.addChild(makeSpacer(demo_ids::detailSpacer));
    auto back = makeButton(demo_ids::detailBack, "返回首页", density);
    back->setOnClick([this] { navigateBack(); });
    root_.addChild(std::move(back));
    attachRoot(root_);
}

} // namespace svkapp
