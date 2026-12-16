#include "dual_web_scene.h"

#include "app_top_bar.h"
#include "demo_ids.h"
#include "demo_urls.h"

#include "svk/web_view.h"

#include <memory>

namespace svkapp {
namespace {

using svk::Color;
using svk::Dimension;

} // namespace

DualWebScene::DualWebScene(float density) : Scene("dual_web"), root_(demo_ids::dualWebRoot) {
    root_.layoutParams().width = Dimension::matchParent();
    root_.layoutParams().height = Dimension::matchParent();
    root_.setBackground(Color::rgba(246, 248, 253));

    root_.addChild(std::make_unique<demo::AppTopBar>(
        demo_ids::dualWebTopBar, density, demo_ids::dualWebTitle, "线上 WebView",
        demo_ids::dualWebBack, "返回", [this] { navigateBack(); }));

    auto body = std::make_unique<svk::Row>(demo_ids::dualWebBody);
    body->layoutParams().width = Dimension::matchParent();
    body->layoutParams().height = Dimension::matchParent();
    body->layoutParams().weight = 1.0F;

    leftWeb_ = static_cast<svk::WebView*>(&body->addChild(std::make_unique<svk::WebView>(
        demo_ids::dualWebLeft, svk::WebUrl{demo::kSn2701RankUrl})));
    leftWeb_->layoutParams().weight = 1.0F;
    leftWeb_->layoutParams().height = Dimension::matchParent();
    leftWeb_->setBackground(Color::rgba(237, 243, 251));

    root_.addChild(std::move(body));
    attachRoot(root_);
}

DualWebScene::~DualWebScene() = default;
svk::View& DualWebScene::root() { return root_; }

} // namespace svkapp
