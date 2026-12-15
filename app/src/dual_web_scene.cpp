#include "dual_web_scene.h"

#include "app_top_bar.h"
#include "demo_ids.h"
#include "demo_urls.h"

#include "svk/web_view.h"

#include <memory>
#include <string>

namespace svkapp {
namespace {

using svk::Color;
using svk::Dimension;

constexpr float kPanelDocumentHeight = 64.0F + 8.0F * 54.0F + 24.0F;

std::string makePanelHtml(const std::string& title, const std::string& itemName,
                          const std::string& accent, const std::string& background) {
    std::string html = R"HTML(<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0, maximum-scale=1.0, user-scalable=no">
<style>
* { box-sizing: border-box; }
html, body { margin: 0; padding: 0; }
body { color: #293142; font-family: sans-serif; }
.header { height: 64px; padding: 10px 12px; }
.title { font-size: 18px; font-weight: 700; line-height: 26px; }
.subtitle { color: #687386; font-size: 11px; line-height: 18px; }
.list { padding: 0 10px 24px; }
.card { height: 46px; margin-bottom: 8px; padding: 0 10px; border-radius: 8px;
        background: #fff; display: flex; align-items: center; font-size: 14px; }
.badge { margin-left: auto; font-size: 11px; }
</style>
</head>
<body>
)HTML";
    html += "<div class=\"header\" style=\"background:" + background + "\">" +
            "<div class=\"title\" style=\"color:" + accent + "\">" + title + "</div>" +
            "<div class=\"subtitle\">本地 HTML · 独立 Web 实例</div></div><div class=\"list\" style=\"background:" +
            background + "\">";
    for (int item = 1; item <= 8; ++item) {
        html += "<div class=\"card\">" + itemName + " " + std::to_string(item) +
                "<span class=\"badge\" style=\"color:" + accent + "\">Web</span></div>";
    }
    html += "</div></body></html>";
    return html;
}

} // namespace

DualWebScene::DualWebScene(float density) : Scene("dual_web"), root_(demo_ids::dualWebRoot) {
    root_.layoutParams().width = Dimension::matchParent();
    root_.layoutParams().height = Dimension::matchParent();
    root_.setBackground(Color::rgba(246, 248, 253));

    root_.addChild(std::make_unique<demo::AppTopBar>(
        demo_ids::dualWebTopBar, density, demo_ids::dualWebTitle, "并列 WebView",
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

    auto divider = std::make_unique<svk::View>(demo_ids::dualWebDivider);
    divider->layoutParams().width = Dimension::fixed(density);
    divider->layoutParams().height = Dimension::matchParent();
    divider->setBackground(Color::rgba(214, 219, 228));
    body->addChild(std::move(divider));

    rightWeb_ = static_cast<svk::WebView*>(&body->addChild(std::make_unique<svk::WebView>(
        demo_ids::dualWebRight,
        makePanelHtml("右侧 WebView", "右侧条目", "#437c59", "#edf7ef"))));
    rightWeb_->layoutParams().weight = 1.0F;
    rightWeb_->layoutParams().height = Dimension::matchParent();
    rightWeb_->setDocumentHeight(kPanelDocumentHeight * density);
    rightWeb_->setBackground(Color::rgba(237, 247, 239));

    root_.addChild(std::move(body));
    attachRoot(root_);
}

DualWebScene::~DualWebScene() = default;
svk::View& DualWebScene::root() { return root_; }

} // namespace svkapp
