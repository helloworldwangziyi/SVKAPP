#include "linked_scene.h"

#include "demo_ids.h"

#include "svk/web_view.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <utility>

namespace svkapp {
namespace {

using svk::Button;
using svk::Canvas;
using svk::Color;
using svk::Dimension;
using svk::DirtyLayout;
using svk::DirtyPaint;
using svk::Point;
using svk::PointerAction;
using svk::PointerEvent;
using svk::Rect;
using svk::RenderView;
using svk::Size;
using svk::TextAlign;
using svk::TextView;

constexpr int kPageCount = 3;

float easeOutCubic(float value) {
    const float inverse = 1.0F - value;
    return 1.0F - inverse * inverse * inverse;
}

std::string makeNewsHtml() {
    std::string html = R"HTML(<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0, maximum-scale=1.0, user-scalable=no">
<style>
* { box-sizing: border-box; }
html, body { margin: 0; padding: 0; background: #f8f0e7; }
body { color: #2a3140; font-family: sans-serif; }
.header { height: 64px; padding: 10px 20px; }
.title { font-size: 20px; font-weight: 700; line-height: 26px; }
.subtitle { color: #7c6e61; font-size: 12px; line-height: 18px; }
.list { padding: 0 18px 24px; }
.card { height: 46px; margin-bottom: 8px; padding: 0 12px; border-radius: 8px;
        background: #fff; color: #484f5c; display: flex; align-items: center; font-size: 15px; }
.badge { margin-left: auto; color: #a26b36; font-size: 12px; }
</style>
</head>
<body>
<div class="header"><div class="title">资讯 WebView</div><div class="subtitle">本地 HTML · C++ 布局与滚动 · 系统 WebView</div></div>
<div class="list">
)HTML";
    for (int item = 1; item <= 28; ++item) {
        html += "<div class=\"card\">本地资讯条目 " + std::to_string(item) +
                "<span class=\"badge\">Web</span></div>";
    }
    html += "</div></body></html>";
    return html;
}

} // namespace

class LinkedView final : public svk::ViewGroup {
public:
    LinkedView(float density, std::function<void()> onBack)
        : ViewGroup(demo_ids::linkedRoot), density_(density) {
        layoutParams_.width = Dimension::matchParent();
        layoutParams_.height = Dimension::matchParent();
        background_ = Color::rgba(246, 247, 251);
        contentOffsets_.fill(0.0F);

        header_ = static_cast<RenderView*>(&addChild(std::make_unique<RenderView>(
            3010, [this](Canvas& canvas, const Rect& bounds) { drawHeader(canvas, bounds); })));
        content_ = static_cast<RenderView*>(&addChild(std::make_unique<RenderView>(
            3011, [this](Canvas& canvas, const Rect& bounds) { drawContent(canvas, bounds); })));
        newsWeb_ = static_cast<svk::WebView*>(&addChild(
            std::make_unique<svk::WebView>(demo_ids::linkedNewsWeb, makeNewsHtml())));
        topBar_ = static_cast<RenderView*>(&addChild(std::make_unique<RenderView>(
            3014, [](Canvas& canvas, const Rect& bounds) {
                canvas.drawRect(bounds, Color::rgba(252, 252, 255));
                canvas.drawLine(Point{bounds.x, bounds.bottom() - 1.0F},
                                Point{bounds.right(), bounds.bottom() - 1.0F},
                                Color::rgba(222, 224, 232), 1.0F);
            })));

        auto title = std::make_unique<TextView>(3012, "多视图联动 C", 20.0F * density_);
        title->setTextAlign(TextAlign::Center);
        title->setBold(true);
        title_ = static_cast<TextView*>(&addChild(std::move(title)));

        const std::array<const char*, kPageCount> tabs{"行情", "资讯", "自选"};
        for (int index = 0; index < kPageCount; ++index) {
            auto tab = std::make_unique<Button>(
                static_cast<svk::ViewId>(demo_ids::linkedTabBase + index), tabs[index], 15.0F * density_);
            tab->setCornerRadius(8.0F * density_);
            tab->setOnClick([this, index] { animateToPage(index, clockSeconds_); });
            tabs_[index] = static_cast<Button*>(&addChild(std::move(tab)));
        }

        auto back = std::make_unique<Button>(demo_ids::linkedBack, "返回", 15.0F * density_);
        back->setBackground(Color::rgba(78, 84, 98));
        back->setOnClick(std::move(onBack));
        back_ = static_cast<Button*>(&addChild(std::move(back)));

        auto menu = std::make_unique<Button>(demo_ids::linkedMenu, "菜单", 15.0F * density_);
        menu->setBackground(Color::rgba(107, 75, 164));
        menu->setOnClick([this] { animateDrawer(drawerTarget_ < 0.5F, clockSeconds_); });
        menu_ = static_cast<Button*>(&addChild(std::move(menu)));
        updateTabStyles();
    }

    Size measure(const svk::Constraints& constraints) override {
        measuredSize_ = Size{constraints.maxWidth, constraints.maxHeight};
        return measuredSize_;
    }

    void layout(const Rect& frame) override {
        View::layout(frame);
        outerOffset_ = svk::clamp(outerOffset_, 0.0F, maxOuterOffset());
        const float topHeight = 60.0F * density_;
        const float headerHeight = 170.0F * density_;
        const float tabHeight = 50.0F * density_;
        const float drawerWidth = frame_.width * 0.34F;
        const float mainShift = -drawerWidth * drawerProgress_ * 0.20F;
        topBarFrame_ = Rect{frame_.x, frame_.y, frame_.width, topHeight};
        headerFrame_ = Rect{
            frame_.x + mainShift,
            topBarFrame_.bottom() - outerOffset_,
            frame_.width,
            headerHeight,
        };
        tabFrame_ = Rect{frame_.x + mainShift, headerFrame_.bottom(), frame_.width, tabHeight};
        contentFrame_ = Rect{
            frame_.x + mainShift,
            tabFrame_.bottom(),
            frame_.width,
            std::max(0.0F, frame_.bottom() - tabFrame_.bottom()),
        };
        header_->layout(headerFrame_);
        content_->layout(contentFrame_);
        newsWeb_->layout(showsNewsWeb() ? contentFrame_ : Rect{});
        newsWeb_->setScrollOffset(contentOffsets_[1]);
        topBar_->layout(topBarFrame_);
        title_->layout(Rect{
            topBarFrame_.x + 82.0F * density_,
            topBarFrame_.y,
            std::max(0.0F, topBarFrame_.width - 164.0F * density_),
            topBarFrame_.height,
        });
        back_->layout(Rect{topBarFrame_.x + 8.0F * density_, topBarFrame_.y + 6.0F * density_,
                           66.0F * density_, topBarFrame_.height - 12.0F * density_});
        menu_->layout(Rect{topBarFrame_.right() - 74.0F * density_, topBarFrame_.y + 6.0F * density_,
                           66.0F * density_, topBarFrame_.height - 12.0F * density_});
        const float tabWidth = tabFrame_.width / static_cast<float>(kPageCount);
        for (int index = 0; index < kPageCount; ++index) {
            tabs_[index]->layout(Rect{
                tabFrame_.x + tabWidth * static_cast<float>(index) + 5.0F * density_,
                tabFrame_.y + 5.0F * density_,
                tabWidth - 10.0F * density_,
                tabFrame_.height - 10.0F * density_,
            });
        }
        for (int index = 0; index < kPageCount; ++index) {
            contentOffsets_[index] = svk::clamp(contentOffsets_[index], 0.0F, maxContentOffset(index));
        }
    }

    void draw(Canvas& canvas) const override {
        ViewGroup::draw(canvas);
    }

    void drawOverlay(Canvas& canvas) const {
        if (!visible() || drawerProgress_ <= 0.0001F) return;
        const float drawerWidth = frame_.width * 0.34F;
        const float drawerLeft = frame_.right() - drawerWidth * drawerProgress_;
        const Rect body{frame_.x, topBarFrame_.bottom(), frame_.width,
                        std::max(0.0F, frame_.bottom() - topBarFrame_.bottom())};
        canvas.drawRect(body, Color::rgba(20, 24, 34, static_cast<uint8_t>(80.0F * drawerProgress_)));
        const Rect drawer{drawerLeft, topBarFrame_.bottom(), drawerWidth * drawerProgress_, body.height};
        canvas.drawRect(drawer, Color::rgba(250, 249, 255));
        canvas.drawText(Rect{drawerLeft + 18.0F * density_, drawer.y + 20.0F * density_,
                             drawer.width - 36.0F * density_, 42.0F * density_},
                        "统一菜单", Color::rgba(62, 43, 100), 21.0F * density_, TextAlign::Left, true);
        for (int index = 0; index < 4; ++index) {
            const float y = drawer.y + (82.0F + 58.0F * static_cast<float>(index)) * density_;
            canvas.drawRect(Rect{drawerLeft + 16.0F * density_, y,
                                 drawer.width - 32.0F * density_, 46.0F * density_},
                            Color::rgba(237, 231, 248), 9.0F * density_);
            canvas.drawText(Rect{drawerLeft + 28.0F * density_, y,
                                 drawer.width - 56.0F * density_, 46.0F * density_},
                            "联动项 " + std::to_string(index + 1), Color::rgba(75, 58, 105),
                            16.0F * density_);
        }
    }

    svk::View* hitTest(Point point) override {
        if (!visible() || !interactive() || !frame_.contains(point)) return nullptr;
        if (drawerProgress_ > 0.0001F && point.y >= topBarFrame_.bottom()) return this;
        return ViewGroup::hitTest(point);
    }

    bool acceptsInput() const override { return true; }

    bool onPointerEvent(const PointerEvent& event) override {
        clockSeconds_ = event.timeSeconds;
        switch (event.action) {
            case PointerAction::Down:
                return onDown(event);
            case PointerAction::Move:
                return onMove(event);
            case PointerAction::Up:
                return onUp(event);
            case PointerAction::Cancel:
                return onCancel(event);
        }
        return false;
    }

    void advance(double timeSeconds) {
        clockSeconds_ = timeSeconds;
        if (pageAnimation_) {
            const float t = svk::clamp(static_cast<float>((timeSeconds - pageStartTime_) / 0.18), 0.0F, 1.0F);
            pageProgress_ = pageStart_ + (pageTarget_ - pageStart_) * easeOutCubic(t);
            if (t >= 1.0F) pageAnimation_ = false;
            markDirty(DirtyLayout | DirtyPaint);
        }
        if (flingActive_) {
            const float dt = svk::clamp(static_cast<float>(timeSeconds - flingLastTime_), 0.0F, 0.05F);
            const float previous = totalOffset();
            applyTotal(previous + flingVelocity_ * dt);
            flingVelocity_ *= std::exp(-5.0F * dt);
            flingLastTime_ = timeSeconds;
            if (std::abs(flingVelocity_) < 20.0F * density_ || totalOffset() == previous) {
                flingActive_ = false;
            }
        }
        if (drawerAnimation_) {
            const float t = svk::clamp(static_cast<float>((timeSeconds - drawerStartTime_) / 0.22), 0.0F, 1.0F);
            drawerProgress_ = drawerStart_ + (drawerTarget_ - drawerStart_) * easeOutCubic(t);
            if (t >= 1.0F) drawerAnimation_ = false;
            markDirty(DirtyLayout | DirtyPaint);
        }
    }

    bool needsFrame() const {
        return pageAnimation_ || drawerAnimation_ || flingActive_;
    }

    void cancelMotion() {
        gesture_ = Gesture::None;
        flingActive_ = false;
        pageAnimation_ = false;
        pageProgress_ = static_cast<float>(currentPage_);
        if (drawerAnimation_) {
            drawerProgress_ = drawerTarget_;
            drawerAnimation_ = false;
        }
        markDirty(DirtyLayout | DirtyPaint);
    }

    bool handleBack() {
        if (drawerTarget_ > 0.0F || drawerProgress_ > 0.0001F) {
            animateDrawer(false, clockSeconds_);
            return true;
        }
        return false;
    }

    int selectedPage() const { return currentPage_; }
    float pageProgress() const { return pageProgress_; }
    float outerOffset() const { return outerOffset_; }
    float drawerProgress() const { return drawerProgress_; }

private:
    enum class Gesture { None, Undecided, Horizontal, Vertical, Drawer };

    float maxOuterOffset() const { return 170.0F * density_; }
    bool showsNewsWeb() const {
        return std::abs(pageProgress_ - 1.0F) < 0.0001F;
    }
    float totalOffset() const { return outerOffset_ + contentOffsets_[currentPage_]; }
    float drawerLeft() const { return frame_.right() - frame_.width * 0.34F * drawerProgress_; }

    float maxContentOffset(int) const {
        const float contentHeight = (64.0F + 28.0F * 54.0F + 24.0F) * density_;
        return std::max(0.0F, contentHeight - contentFrame_.height);
    }

    void applyTotal(float total) {
        outerOffset_ = svk::clamp(total, 0.0F, maxOuterOffset());
        contentOffsets_[currentPage_] = svk::clamp(
            total - maxOuterOffset(), 0.0F, maxContentOffset(currentPage_));
        markDirty(DirtyLayout | DirtyPaint);
    }

    bool onDown(const PointerEvent& event) {
        if (event.position.y < topBarFrame_.bottom()) return false;
        pageAnimation_ = false;
        flingActive_ = false;
        gesture_ = Gesture::Undecided;
        start_ = event.position;
        last_ = event.position;
        lastEventTime_ = event.timeSeconds;
        startInContent_ = contentFrame_.contains(event.position);
        startPageProgress_ = pageProgress_;
        startOuterOffset_ = outerOffset_;
        startContentOffset_ = contentOffsets_[currentPage_];
        horizontalVelocity_ = 0.0F;
        verticalVelocity_ = 0.0F;
        if (drawerProgress_ > 0.0001F) gesture_ = Gesture::Drawer;
        return true;
    }

    bool onMove(const PointerEvent& event) {
        if (gesture_ == Gesture::None || gesture_ == Gesture::Drawer) return true;
        const float dx = event.position.x - start_.x;
        const float dy = event.position.y - start_.y;
        if (gesture_ == Gesture::Undecided) {
            if (std::abs(dx) < 8.0F * density_ && std::abs(dy) < 8.0F * density_) return true;
            gesture_ = startInContent_ && std::abs(dx) > std::abs(dy) ? Gesture::Horizontal : Gesture::Vertical;
        }
        const float dt = static_cast<float>(event.timeSeconds - lastTime(event));
        if (dt > 0.0001F) {
            const float vx = (event.position.x - last_.x) / dt;
            const float vy = -(event.position.y - last_.y) / dt;
            horizontalVelocity_ = horizontalVelocity_ * 0.65F + vx * 0.35F;
            verticalVelocity_ = verticalVelocity_ * 0.65F + vy * 0.35F;
        }
        if (gesture_ == Gesture::Horizontal && contentFrame_.width > 0.0F) {
            pageProgress_ = svk::clamp(startPageProgress_ - dx / contentFrame_.width,
                                       0.0F, static_cast<float>(kPageCount - 1));
            markDirty(DirtyLayout | DirtyPaint);
        } else if (gesture_ == Gesture::Vertical) {
            applyTotal(startOuterOffset_ + startContentOffset_ - dy);
        }
        last_ = event.position;
        lastEventTime_ = event.timeSeconds;
        return true;
    }

    bool onUp(const PointerEvent& event) {
        const Gesture completed = gesture_;
        gesture_ = Gesture::None;
        if (completed == Gesture::Drawer) {
            if (event.position.x < drawerLeft()) animateDrawer(false, event.timeSeconds);
            return true;
        }
        if (completed == Gesture::Horizontal) {
            float predicted = pageProgress_;
            if (contentFrame_.width > 0.0F) {
                predicted -= horizontalVelocity_ * 0.12F / contentFrame_.width;
            }
            const int target = static_cast<int>(std::lround(svk::clamp(
                predicted, 0.0F, static_cast<float>(kPageCount - 1))));
            animateToPage(target, event.timeSeconds);
        } else if (completed == Gesture::Vertical && std::abs(verticalVelocity_) > 120.0F * density_) {
            flingVelocity_ = verticalVelocity_;
            flingLastTime_ = event.timeSeconds;
            flingActive_ = true;
            markDirty(DirtyLayout | DirtyPaint);
        }
        return true;
    }

    bool onCancel(const PointerEvent&) {
        if (gesture_ == Gesture::Horizontal) {
            animateToPage(static_cast<int>(std::lround(pageProgress_)), clockSeconds_);
        }
        gesture_ = Gesture::None;
        verticalVelocity_ = 0.0F;
        return true;
    }

    double lastTime(const PointerEvent& event) const {
        return lastEventTime_ > 0.0 ? lastEventTime_ : event.timeSeconds - 0.016;
    }

    void animateToPage(int page, double timeSeconds) {
        currentPage_ = std::max(0, std::min(page, kPageCount - 1));
        pageStart_ = pageProgress_;
        pageTarget_ = static_cast<float>(currentPage_);
        pageStartTime_ = timeSeconds;
        pageAnimation_ = true;
        updateTabStyles();
        markDirty(DirtyLayout | DirtyPaint);
    }

    void animateDrawer(bool open, double timeSeconds) {
        drawerStart_ = drawerProgress_;
        drawerTarget_ = open ? 1.0F : 0.0F;
        drawerStartTime_ = timeSeconds;
        drawerAnimation_ = true;
        gesture_ = Gesture::None;
        flingActive_ = false;
        markDirty(DirtyLayout | DirtyPaint);
    }

    void updateTabStyles() {
        for (int index = 0; index < kPageCount; ++index) {
            if (tabs_[index] == nullptr) continue;
            tabs_[index]->setBackground(index == currentPage_
                ? Color::rgba(81, 91, 180)
                : Color::rgba(220, 222, 232));
            tabs_[index]->setTextColor(index == currentPage_
                ? Color::rgba(255, 255, 255)
                : Color::rgba(75, 78, 92));
        }
    }

    void drawHeader(Canvas& canvas, const Rect& bounds) const {
        canvas.drawRect(bounds, Color::rgba(68, 116, 176));
        canvas.drawText(Rect{bounds.x + 24.0F * density_, bounds.y + 22.0F * density_,
                             bounds.width - 48.0F * density_, 44.0F * density_},
                        "共享 Header · 同帧联动", Color::rgba(255, 255, 255),
                        23.0F * density_, TextAlign::Left, true);
        canvas.drawText(Rect{bounds.x + 24.0F * density_, bounds.y + 82.0F * density_,
                             bounds.width - 48.0F * density_, 36.0F * density_},
                        "外层偏移 " + std::to_string(static_cast<int>(outerOffset_ / density_)) +
                            " · 当前页 " + std::to_string(currentPage_ + 1),
                        Color::rgba(222, 235, 250), 16.0F * density_);
        canvas.drawLine(Point{bounds.x + 24.0F * density_, bounds.bottom() - 20.0F * density_},
                        Point{bounds.right() - 24.0F * density_, bounds.bottom() - 20.0F * density_},
                        Color::rgba(151, 188, 224), 2.0F * density_);
    }

    void drawContent(Canvas& canvas, const Rect& bounds) const {
        static const std::array<Color, kPageCount> colors{
            Color::rgba(235, 243, 251), Color::rgba(248, 240, 231), Color::rgba(235, 247, 239)};
        static const std::array<const char*, kPageCount> names{"行情视图", "资讯视图", "自选视图"};
        canvas.pushClip(bounds);
        for (int page = 0; page < kPageCount; ++page) {
            const float left = bounds.x + (static_cast<float>(page) - pageProgress_) * bounds.width;
            const Rect pageBounds{left, bounds.y, bounds.width, bounds.height};
            if (pageBounds.right() < bounds.left() || pageBounds.left() > bounds.right()) continue;
            canvas.drawRect(pageBounds, colors[page]);
            if (page == 1) {
                if (!showsNewsWeb()) {
                    canvas.drawText(Rect{left + 20.0F * density_, bounds.y + 12.0F * density_,
                                         bounds.width - 40.0F * density_, 42.0F * density_},
                                    "资讯 WebView", Color::rgba(42, 49, 64), 20.0F * density_,
                                    TextAlign::Left, true);
                }
                continue;
            }
            canvas.drawText(Rect{left + 20.0F * density_, bounds.y + 12.0F * density_,
                                 bounds.width - 40.0F * density_, 42.0F * density_},
                            names[page], Color::rgba(42, 49, 64), 20.0F * density_, TextAlign::Left, true);
            for (int item = 0; item < 28; ++item) {
                const float y = bounds.y + (64.0F + static_cast<float>(item) * 54.0F) * density_
                    - contentOffsets_[page];
                if (y > bounds.bottom() || y + 48.0F * density_ < bounds.y) continue;
                canvas.drawRect(Rect{left + 18.0F * density_, y,
                                     bounds.width - 36.0F * density_, 46.0F * density_},
                                Color::rgba(255, 255, 255), 8.0F * density_);
                canvas.drawText(Rect{left + 30.0F * density_, y,
                                     bounds.width - 60.0F * density_, 46.0F * density_},
                                names[page] + std::string(" · 本地条目 ") + std::to_string(item + 1),
                                Color::rgba(72, 79, 92), 15.0F * density_);
            }
        }
        canvas.popClip();
    }

    float density_;
    RenderView* header_ = nullptr;
    RenderView* content_ = nullptr;
    svk::WebView* newsWeb_ = nullptr;
    RenderView* topBar_ = nullptr;
    TextView* title_ = nullptr;
    std::array<Button*, kPageCount> tabs_{};
    Button* back_ = nullptr;
    Button* menu_ = nullptr;
    Rect topBarFrame_;
    Rect headerFrame_;
    Rect tabFrame_;
    Rect contentFrame_;
    std::array<float, kPageCount> contentOffsets_{};
    int currentPage_ = 0;
    float pageProgress_ = 0.0F;
    float outerOffset_ = 0.0F;
    float drawerProgress_ = 0.0F;
    Gesture gesture_ = Gesture::None;
    Point start_;
    Point last_;
    bool startInContent_ = false;
    float startPageProgress_ = 0.0F;
    float startOuterOffset_ = 0.0F;
    float startContentOffset_ = 0.0F;
    float horizontalVelocity_ = 0.0F;
    float verticalVelocity_ = 0.0F;
    double lastEventTime_ = 0.0;
    bool pageAnimation_ = false;
    float pageStart_ = 0.0F;
    float pageTarget_ = 0.0F;
    double pageStartTime_ = 0.0;
    bool flingActive_ = false;
    float flingVelocity_ = 0.0F;
    double flingLastTime_ = 0.0;
    bool drawerAnimation_ = false;
    float drawerStart_ = 0.0F;
    float drawerTarget_ = 0.0F;
    double drawerStartTime_ = 0.0;
    double clockSeconds_ = 0.0;
};

LinkedScene::LinkedScene(float density)
    : Scene("linked"), view_(std::make_unique<LinkedView>(density, [this] { navigateBack(); })) {
    attachRoot(*view_);
}

LinkedScene::~LinkedScene() = default;
svk::View& LinkedScene::root() { return *view_; }
void LinkedScene::onPause() { view_->cancelMotion(); }
void LinkedScene::onFrame(double timeSeconds) { view_->advance(timeSeconds); }
void LinkedScene::drawOverlay(svk::Canvas& canvas) const { view_->drawOverlay(canvas); }
bool LinkedScene::needsFrame() const { return view_->needsFrame(); }
bool LinkedScene::handleBack() { return view_->handleBack(); }
int LinkedScene::selectedPage() const { return view_->selectedPage(); }
float LinkedScene::pageProgress() const { return view_->pageProgress(); }
float LinkedScene::outerOffset() const { return view_->outerOffset(); }
float LinkedScene::drawerProgress() const { return view_->drawerProgress(); }

} // namespace svkapp
