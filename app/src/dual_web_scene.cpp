#include "dual_web_scene.h"

#include "demo_ids.h"

#include "svk/web_view.h"

#include <algorithm>
#include <string>
#include <utility>

namespace svkapp {
namespace {

using svk::Button;
using svk::Canvas;
using svk::Color;
using svk::Dimension;
using svk::Point;
using svk::Rect;
using svk::Size;
using svk::TextAlign;
using svk::TextView;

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

class DualWebView final : public svk::ViewGroup {
public:
    DualWebView(float density, std::function<void()> onBack)
        : ViewGroup(demo_ids::dualWebRoot), density_(density) {
        layoutParams_.width = Dimension::matchParent();
        layoutParams_.height = Dimension::matchParent();
        background_ = Color::rgba(246, 248, 253);

        leftWeb_ = static_cast<svk::WebView*>(&addChild(std::make_unique<svk::WebView>(
            demo_ids::dualWebLeft,
            makePanelHtml("左侧 WebView", "左侧条目", "#315f9d", "#edf3fb"))));
        leftWeb_->setDocumentHeight(kPanelDocumentHeight * density_);
        leftWeb_->setBackground(Color::rgba(237, 243, 251));
        rightWeb_ = static_cast<svk::WebView*>(&addChild(std::make_unique<svk::WebView>(
            demo_ids::dualWebRight,
            makePanelHtml("右侧 WebView", "右侧条目", "#437c59", "#edf7ef"))));
        rightWeb_->setDocumentHeight(kPanelDocumentHeight * density_);
        rightWeb_->setBackground(Color::rgba(237, 247, 239));

        auto title = std::make_unique<TextView>(demo_ids::dualWebTitle, "并列 WebView", 20.0F * density_);
        title->setTextAlign(TextAlign::Center);
        title->setBold(true);
        title_ = static_cast<TextView*>(&addChild(std::move(title)));

        auto back = std::make_unique<Button>(demo_ids::dualWebBack, "返回", 15.0F * density_);
        back->setBackground(Color::rgba(78, 84, 98));
        back->setOnClick(std::move(onBack));
        back_ = static_cast<Button*>(&addChild(std::move(back)));
    }

    Size measure(const svk::Constraints& constraints) override {
        measuredSize_ = Size{constraints.maxWidth, constraints.maxHeight};
        return measuredSize_;
    }

    void layout(const Rect& frame) override {
        View::layout(frame);
        topBarFrame_ = Rect{frame_.x, frame_.y, frame_.width, 60.0F * density_};
        title_->layout(Rect{
            topBarFrame_.x + 82.0F * density_, topBarFrame_.y,
            std::max(0.0F, topBarFrame_.width - 164.0F * density_), topBarFrame_.height});
        back_->layout(Rect{topBarFrame_.x + 8.0F * density_, topBarFrame_.y + 6.0F * density_,
                           66.0F * density_, topBarFrame_.height - 12.0F * density_});

        const float gap = density_;
        const float bodyY = topBarFrame_.bottom();
        const float bodyHeight = std::max(0.0F, frame_.bottom() - bodyY);
        const float panelWidth = std::max(0.0F, (frame_.width - gap) * 0.5F);
        leftWeb_->layout(Rect{frame_.x, bodyY, panelWidth, bodyHeight});
        dividerFrame_ = Rect{frame_.x + panelWidth, bodyY, gap, bodyHeight};
        rightWeb_->layout(Rect{dividerFrame_.right(), bodyY, panelWidth, bodyHeight});
    }

protected:
    void onDraw(Canvas& canvas) const override {
        canvas.drawRect(topBarFrame_, Color::rgba(252, 252, 255));
        canvas.drawLine(Point{topBarFrame_.x, topBarFrame_.bottom() - density_},
                        Point{topBarFrame_.right(), topBarFrame_.bottom() - density_},
                        Color::rgba(222, 224, 232), density_);
        canvas.drawRect(dividerFrame_, Color::rgba(214, 219, 228));
    }

private:
    float density_;
    svk::WebView* leftWeb_ = nullptr;
    svk::WebView* rightWeb_ = nullptr;
    TextView* title_ = nullptr;
    Button* back_ = nullptr;
    Rect topBarFrame_;
    Rect dividerFrame_;
};

DualWebScene::DualWebScene(float density)
    : Scene("dual_web"),
      view_(std::make_unique<DualWebView>(density, [this] { navigateBack(); })) {
    attachRoot(*view_);
}

DualWebScene::~DualWebScene() = default;
svk::View& DualWebScene::root() { return *view_; }

} // namespace svkapp
