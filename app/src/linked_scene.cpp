#include "linked_scene.h"

#include "app_top_bar.h"
#include "demo_ids.h"
#include "demo_urls.h"
#include "dual_web_scene.h"

#include "svk/pager.h"
#include "svk/scroll.h"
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
constexpr int kNewsPage = 1;
constexpr int kFavoritesPage = 2;
// 自绘列表和本地 Web 的高度以逻辑像素计，包含 64 的页首、28 张卡片及间距、24 的底部留白。
// 远程 URL 的初始高度未知，平台加载后回报；调整本地内容尺寸时同步更新这里。
constexpr float kDocumentHeight = 64.0F + 28.0F * 54.0F + 24.0F;

float easeOutCubic(float value) {
    const float inverse = 1.0F - value;
    return 1.0F - inverse * inverse * inverse;
}

std::string makeFavoritesHtml() {
    std::string html = R"HTML(<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0, maximum-scale=1.0, user-scalable=no">
<style>
* { box-sizing: border-box; }
html, body { margin: 0; padding: 0; background: #edf7ef; }
body { color: #2a3140; font-family: sans-serif; }
.header { height: 64px; padding: 10px 20px; }
.title { font-size: 20px; font-weight: 700; line-height: 26px; }
.subtitle { color: #66806b; font-size: 12px; line-height: 18px; }
.list { padding: 0 18px 24px; }
.card { height: 46px; margin-bottom: 8px; padding: 0 12px; border-radius: 8px;
        background: #fff; color: #484f5c; display: flex; align-items: center; font-size: 15px; }
.badge { margin-left: auto; color: #398052; font-size: 12px; }
</style>
</head>
<body>
<div class="header"><div class="title">自选 WebView</div><div class="subtitle">本地 HTML · C++ 布局与滚动 · 系统 WebView</div></div>
<div class="list">
)HTML";
    for (int item = 1; item <= 28; ++item) {
        html += "<div class=\"card\">自选条目 " + std::to_string(item) +
                "<span class=\"badge\">Web</span></div>";
    }
    html += "</div></body></html>";
    return html;
}

} // namespace

// C 页在 UI 线程维护手势和页面策略，通用分页、滚动与惯性由 core 模型推进。
// 抽屉由 Scene 的 Overlay 管线持有和驱动；布局只读取进度联动正文与 Web。
class LinkedView final : public svk::ViewGroup {
public:
    LinkedView(float density, std::function<void()> onBack, svk::DrawerView& drawer)
        : ViewGroup(demo_ids::linkedRoot), density_(density), drawer_(&drawer) {
        layoutParams_.width = Dimension::matchParent();
        layoutParams_.height = Dimension::matchParent();
        background_ = Color::rgba(246, 247, 251);

        header_ = static_cast<RenderView*>(&addChild(std::make_unique<RenderView>(
            3010, [this](Canvas& canvas, const Rect& bounds) { drawHeader(canvas, bounds); })));
        content_ = static_cast<RenderView*>(&addChild(std::make_unique<RenderView>(
            3011, [this](Canvas& canvas, const Rect& bounds) { drawContent(canvas, bounds); })));
        webViewport_ = static_cast<svk::ViewGroup*>(&addChild(std::make_unique<svk::ViewGroup>(3015)));
        newsWeb_ = static_cast<svk::WebView*>(&webViewport_->addChild(std::make_unique<svk::WebView>(
            demo_ids::linkedNewsWeb, svk::WebUrl{demo::kSn2701RankUrl})));
        newsWeb_->setBackground(Color::rgba(248, 240, 231));
        favoritesWeb_ = static_cast<svk::WebView*>(&webViewport_->addChild(
            std::make_unique<svk::WebView>(demo_ids::linkedFavoritesWeb, makeFavoritesHtml())));
        favoritesWeb_->setDocumentHeight(kDocumentHeight * density_);
        favoritesWeb_->setInputMode(svk::WebInputMode::Scene);
        favoritesWeb_->setBackground(Color::rgba(237, 247, 239));
        topBar_ = static_cast<demo::AppTopBar*>(&addChild(std::make_unique<demo::AppTopBar>(
            demo_ids::linkedTopBar, density_, 3012, "多视图联动 C", demo_ids::linkedBack, "返回",
            std::move(onBack), demo_ids::linkedMenu, "菜单",
            [this] { drawer_->toggle(clockSeconds_); }, 1.0F)));

        const std::array<const char*, kPageCount> tabs{"行情", "资讯", "自选"};
        for (int index = 0; index < kPageCount; ++index) {
            auto tab = std::make_unique<Button>(
                static_cast<svk::ViewId>(demo_ids::linkedTabBase + index), tabs[index], 15.0F * density_);
            tab->setCornerRadius(8.0F * density_);
            tab->setOnClick([this, index] { animateToPage(index, clockSeconds_); });
            tabs_[index] = static_cast<Button*>(&addChild(std::move(tab)));
        }
        // 进入 C 页时 Header 已收起，Tab 停在安全区底部，正文从屏幕外开始。
        outerOffset_ = maxOuterOffset();
        updateTabStyles();
    }

    Size measure(const svk::Constraints& constraints) override {
        measuredSize_ = Size{constraints.maxWidth, constraints.maxHeight};
        return measuredSize_;
    }

    // frame 由 Application 按安全区约束提供。这里派生几何，并在视口变化时校正滚动边界。
    void layout(const Rect& frame) override {
        View::layout(frame);
        outerOffset_ = svk::clamp(outerOffset_, 0.0F, maxOuterOffset());
        const float topHeight = 60.0F * density_;
        const float headerHeight = 170.0F * density_;
        const float tabHeight = 50.0F * density_;
        const float drawerWidth = frame_.width * 0.34F;
        const float revealOffset = ensureEntryRevealOffset();
        // 抽屉展开时带动正文和 Tab 左移，固定顶栏仍留在安全区原位。
        const float mainShift = -drawerWidth * drawer_->progress() * 0.20F;
        topBarFrame_ = Rect{frame_.x, frame_.y, frame_.width, topHeight};
        headerFrame_ = Rect{
            frame_.x + mainShift,
            topBarFrame_.bottom() - outerOffset_,
            frame_.width,
            headerHeight,
        };
        tabFrame_ = Rect{frame_.x + mainShift, headerFrame_.bottom() + revealOffset, frame_.width, tabHeight};
        contentFrame_ = Rect{
            frame_.x + mainShift,
            tabFrame_.bottom(),
            frame_.width,
            std::max(0.0F, frame_.bottom() - tabFrame_.bottom()),
        };
        header_->layout(headerFrame_);
        content_->layout(contentFrame_);
        // 父容器提供当前可见裁剪，子节点提供随分页移动的完整位置。
        // Header 收缩时，描述中的 Web 视口高度仍取完全收起时的高度。
        webViewport_->layout(contentFrame_);
        newsWeb_->setInputMode(drawer_->progress() > 0.0001F ? svk::WebInputMode::Scene
                                                             : svk::WebInputMode::Coordinated);
        newsWeb_->layout(Rect{pageLeft(contentFrame_, kNewsPage), contentFrame_.y,
                              contentFrame_.width, scrollViewportHeight()});
        favoritesWeb_->layout(Rect{pageLeft(contentFrame_, kFavoritesPage), contentFrame_.y,
                                   contentFrame_.width, scrollViewportHeight()});
        // 文档或视口变化由 ScrollModel 统一夹取偏移，恢复目标保留到用户再次滚动。
        for (int page = 0; page < kPageCount; ++page) {
            contentOffsets_[page].setExtents(pageDocumentHeight(page), scrollViewportHeight());
        }
        if (resumeNewsOffset_ > 0.0F) contentOffsets_[kNewsPage].setOffset(resumeNewsOffset_);
        newsWeb_->setScrollOffset(contentOffsets_[kNewsPage].offset());
        favoritesWeb_->setScrollOffset(contentOffsets_[kFavoritesPage].offset());
        topBar_->layout(topBarFrame_);
        const float tabWidth = tabFrame_.width / static_cast<float>(kPageCount);
        for (int index = 0; index < kPageCount; ++index) {
            tabs_[index]->layout(Rect{
                tabFrame_.x + tabWidth * static_cast<float>(index) + 5.0F * density_,
                tabFrame_.y + 5.0F * density_,
                tabWidth - 10.0F * density_,
                tabFrame_.height - 10.0F * density_,
            });
        }
    }

    void draw(Canvas& canvas) const override {
        ViewGroup::draw(canvas);
    }

    // C 页只追加自己的滚动条；抽屉由 Scene 的通用 Overlay 路径随后绘制。
    void drawOverlay(Canvas& canvas) const {
        if (visible()) drawWebScrollbar(canvas);
    }

    svk::View* hitTest(Point point) override {
        if (!visible() || !interactive() || !frame_.contains(point)) return nullptr;
        if (entryRevealOffset_ > 0.0001F && tabFrame_.contains(point)) return this;
        return ViewGroup::hitTest(point);
    }

    bool acceptsInput() const override { return true; }

    // InputDispatcher 在按下时确定接收者，之后把同一指针的事件交给原接收者。
    // 根节点在按下时返回 false 表示拒绝这一段手势。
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

    // 由 Scene 在当前帧布局前调用。timeSeconds 与输入事件共用宿主的秒时钟。
    void advance(double timeSeconds) {
        clockSeconds_ = timeSeconds;
        if (pager_.advance(timeSeconds)) markDirty(DirtyLayout | DirtyPaint);
        // Web 页用更慢的指数衰减，FlingModel 负责按帧积分和边界停止。
        fling_.advance(timeSeconds, currentPageIsWeb() ? 3.0F : 5.0F, 20.0F * density_,
                       [this](float delta) { return scrollBy(delta); });
    }

    bool needsFrame() const {
        return pager_.animating() || fling_.active();
    }

    // Scene 暂停时结束手势和惯性，分页与抽屉收束到已选目标，保留当前滚动位置。
    void cancelMotion() {
        resumeNewsOffset_ = std::max(resumeNewsOffset_, contentOffsets_[kNewsPage].offset());
        gesture_ = Gesture::None;
        fling_.stop();
        pager_.finishImmediately();
        markDirty(DirtyLayout | DirtyPaint);
    }

    int selectedPage() const { return pager_.selectedPage(); }
    float pageProgress() const { return pager_.progress(); }
    float outerOffset() const { return outerOffset_; }
    float drawerProgress() const { return drawer_->progress(); }
    float entryRevealOffset() const { return entryRevealOffset_; }

private:
    enum class Gesture { None, Undecided, Horizontal, Vertical };

    int currentPage() const { return pager_.selectedPage(); }
    float pagerProgress() const { return pager_.progress(); }
    float maxOuterOffset() const { return 170.0F * density_; }
    float maxEntryRevealOffset() const {
        return std::max(0.0F, frame_.height - 60.0F * density_ - 50.0F * density_);
    }
    bool currentPageIsWeb() const { return currentPage() == kNewsPage || currentPage() == kFavoritesPage; }
    float ensureEntryRevealOffset() {
        if (entryRevealOffset_ < 0.0F) entryRevealOffset_ = maxEntryRevealOffset();
        entryRevealOffset_ = svk::clamp(entryRevealOffset_, 0.0F, maxEntryRevealOffset());
        return entryRevealOffset_;
    }
    // bounds 是分页容器在 Scene 内的位置。自绘页和 Web 页用同一公式定位，整数页正好居中。
    float pageLeft(const Rect& bounds, int page) const {
        return bounds.x + (static_cast<float>(page) - pagerProgress()) * bounds.width;
    }

    // Header 完全收起时的内容高度。页内滚动上限与此高度关联，收起途中不会变化。
    float scrollViewportHeight() const {
        return std::max(0.0F, frame_.bottom() - topBarFrame_.bottom() - tabFrame_.height);
    }

    int tabAt(Point point) const {
        if (!tabFrame_.contains(point) || tabFrame_.width <= 0.0F) return -1;
        const int index = static_cast<int>((point.x - tabFrame_.x) /
                                           (tabFrame_.width / static_cast<float>(kPageCount)));
        return index >= 0 && index < kPageCount ? index : -1;
    }

    float pageDocumentHeight(int page) const {
        if (page == kNewsPage) return newsWeb_->documentHeight();
        if (page == kFavoritesPage) return favoritesWeb_->documentHeight();
        return kDocumentHeight * density_;
    }

    float maxContentOffset(int page) const {
        return std::max(0.0F, pageDocumentHeight(page) - scrollViewportHeight());
    }

    // delta 是本段滚动的物理像素位移，手指上滑为正。首次进入时先把底部内容拉入视口。
    // 内容完全拉入后继续滚动当前页，下滑按现有的页内滚动和 Header 规则处理。
    // 两层偏移都未改变时返回 false，惯性据此停在边界。
    bool scrollBy(float delta) {
        if (currentPage() == kNewsPage) resumeNewsOffset_ = 0.0F;
        const float previousOuter = outerOffset_;
        const float previousReveal = entryRevealOffset_;
        auto& inner = contentOffsets_[currentPage()];
        inner.setExtents(pageDocumentHeight(currentPage()), scrollViewportHeight());
        const float previousInner = inner.offset();
        if (delta > 0.0F) {
            entryRevealOffset_ = std::max(0.0F, previousReveal - delta);
            const float remaining = delta - (previousReveal - entryRevealOffset_);
            outerOffset_ = std::min(maxOuterOffset(), previousOuter + remaining);
            inner.scrollBy(remaining - (outerOffset_ - previousOuter));
        } else if (previousReveal > 0.0F) {
            const float reveal = std::min(maxEntryRevealOffset(), previousReveal - delta);
            entryRevealOffset_ = reveal;
        } else {
            inner.scrollBy(delta);
            outerOffset_ = std::max(0.0F, previousOuter + (delta - (inner.offset() - previousInner)));
        }
        if (entryRevealOffset_ == previousReveal && outerOffset_ == previousOuter &&
            inner.offset() == previousInner) return false;
        if (entryRevealOffset_ != previousReveal || outerOffset_ != previousOuter) {
            markDirty(DirtyLayout | DirtyPaint);
        } else if (currentPage() == kNewsPage) {
            newsWeb_->setScrollOffset(inner.offset());
        } else if (currentPage() == kFavoritesPage) {
            favoritesWeb_->setScrollOffset(inner.offset());
        } else {
            markDirty(DirtyPaint);
        }
        return true;
    }

    bool onDown(const PointerEvent& event) {
        if (event.position.y < topBarFrame_.bottom()) return false;
        pager_.beginDrag();
        fling_.stop();
        gesture_ = Gesture::Undecided;
        start_ = event.position;
        last_ = event.position;
        lastEventTime_ = event.timeSeconds;
        startInContent_ = contentFrame_.contains(event.position);
        startInTab_ = tabAt(event.position) >= 0;
        startTab_ = tabAt(event.position);
        horizontalVelocity_ = 0.0F;
        verticalVelocity_ = 0.0F;
        return true;
    }

    bool onMove(const PointerEvent& event) {
        if (gesture_ == Gesture::None) return true;
        const float dx = event.position.x - start_.x;
        // 方向由分发器锁定，只有从正文按下才能进入横向分页。
        if (gesture_ == Gesture::Undecided) {
            if (event.axis == svk::DragAxis::Pending) return true;
            gesture_ = startInContent_ && event.axis == svk::DragAxis::Horizontal
                ? Gesture::Horizontal : Gesture::Vertical;
        }
        // 横向从按下位置计算总位移，纵向消费相邻采样的增量，避免反向拖动时补偿越界距离。
        const float verticalDelta = last_.y - event.position.y;
        const float dt = static_cast<float>(event.timeSeconds - lastEventTime_);
        if (dt > 0.0001F) {
            const float vx = (event.position.x - last_.x) / dt;
            const float vy = verticalDelta / dt;
            horizontalVelocity_ = horizontalVelocity_ * 0.65F + vx * 0.35F;
            // 纵向速度按采样间隔平滑，反向后丢弃旧方向的速度，避免抬手时向旧方向滑行。
            const float weight = std::exp(-dt / 0.04F);
            if (vy * verticalVelocity_ < 0.0F) verticalVelocity_ = 0.0F;
            verticalVelocity_ = verticalVelocity_ * weight + vy * (1.0F - weight);
        }
        if (gesture_ == Gesture::Horizontal && contentFrame_.width > 0.0F) {
            pager_.dragTo(pager_.dragOrigin() - dx / contentFrame_.width);
            markDirty(DirtyLayout | DirtyPaint);
        } else if (gesture_ == Gesture::Vertical) {
            scrollBy(verticalDelta);
        }
        last_ = event.position;
        lastEventTime_ = event.timeSeconds;
        return true;
    }

    bool onUp(const PointerEvent& event) {
        const Gesture completed = gesture_;
        gesture_ = Gesture::None;
        if (completed == Gesture::Horizontal) {
            // 用当前速度外推短距离，再选择最近整数页，让短促快滑也能切页。
            float predicted = pagerProgress();
            if (contentFrame_.width > 0.0F) {
                predicted -= horizontalVelocity_ * 0.12F / contentFrame_.width;
            }
            pager_.settleFromDrag(predicted, event.timeSeconds);
            updateTabStyles();
            markDirty(DirtyLayout | DirtyPaint);
            return true;
        }
        if (completed == Gesture::Undecided && startInTab_ && tabAt(event.position) == startTab_) {
            animateToPage(startTab_, event.timeSeconds);
            startInTab_ = false;
            return true;
        }
        if (pagerProgress() != static_cast<float>(currentPage())) animateToPage(currentPage(), event.timeSeconds);
        // 停住一段时间再抬手视作结束拖动。Web 页另外限制初速，避免短时间的高速度样本造成跳动。
        if (completed == Gesture::Vertical && event.timeSeconds - lastEventTime_ <= 0.10 &&
            std::abs(verticalVelocity_) > 120.0F * density_) {
            const float limit = 4500.0F * density_;
            const float velocity = currentPageIsWeb() ? svk::clamp(verticalVelocity_, -limit, limit) : verticalVelocity_;
            fling_.start(velocity, event.timeSeconds);
            markDirty(DirtyLayout | DirtyPaint);
        }
        return true;
    }

    // 取消横拖时就近收束到相邻页，其余情况恢复被按下打断的切页。取消不启动惯性。
    bool onCancel(const PointerEvent&) {
        if (gesture_ == Gesture::Horizontal) {
            pager_.cancelDrag(clockSeconds_);
            updateTabStyles();
            markDirty(DirtyLayout | DirtyPaint);
        } else if (!pager_.animating() && pagerProgress() != static_cast<float>(currentPage())) {
            animateToPage(currentPage(), clockSeconds_);
        }
        gesture_ = Gesture::None;
        startInTab_ = false;
        verticalVelocity_ = 0.0F;
        return true;
    }

    // Tab 点击从这里提交目标页；横拖收束由 PagerModel 直接处理相邻页限制。
    void animateToPage(int page, double timeSeconds) {
        pager_.animateTo(page, timeSeconds);
        fling_.stop();
        updateTabStyles();
        markDirty(DirtyLayout | DirtyPaint);
    }

    void updateTabStyles() {
        for (int index = 0; index < kPageCount; ++index) {
            if (tabs_[index] == nullptr) continue;
            tabs_[index]->setBackground(index == currentPage()
                ? Color::rgba(81, 91, 180)
                : Color::rgba(220, 222, 232));
            tabs_[index]->setTextColor(index == currentPage()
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
                            " · 当前页 " + std::to_string(currentPage() + 1),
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
            const float left = pageLeft(bounds, page);
            const Rect pageBounds{left, bounds.y, bounds.width, bounds.height};
            if (pageBounds.right() <= bounds.left() || pageBounds.left() >= bounds.right()) continue;
            canvas.drawRect(pageBounds, colors[page]);
            if (page == kNewsPage || page == kFavoritesPage) continue;
            canvas.drawText(Rect{left + 20.0F * density_, bounds.y + 12.0F * density_,
                                 bounds.width - 40.0F * density_, 42.0F * density_},
                            names[page], Color::rgba(42, 49, 64), 20.0F * density_, TextAlign::Left, true);
            for (int item = 0; item < 28; ++item) {
                const float y = bounds.y + (64.0F + static_cast<float>(item) * 54.0F) * density_
                    - contentOffsets_[page].offset();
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

    // 滑块的位置按当前 Web 页滚动比例计算，高度随当前可见范围变化。
    // 滑块贴着 Web 页右边缘，并按正文裁剪，横滑时与网页一起进出视口。
    void drawWebScrollbar(Canvas& canvas) const {
        const svk::WebView* webView = currentPage() == kNewsPage ? newsWeb_ :
            (currentPage() == kFavoritesPage ? favoritesWeb_ : nullptr);
        if (webView == nullptr) return;
        const Rect& web = webView->frame();
        const float range = maxContentOffset(currentPage());
        const float inset = 4.0F * density_;
        const float trackHeight = contentFrame_.height - 2.0F * inset;
        if (range <= 0.0F || trackHeight <= 0.0F || web.empty() ||
            web.left() >= contentFrame_.right() || web.right() <= contentFrame_.left()) return;
        const float thumbHeight = std::min(trackHeight, std::max(18.0F * density_,
            trackHeight * contentFrame_.height / pageDocumentHeight(currentPage())));
        const float y = contentFrame_.top() + inset +
            (trackHeight - thumbHeight) * contentOffsets_[currentPage()].offset() / range;
        canvas.pushClip(frame_);
        canvas.pushClip(contentFrame_);
        canvas.drawRect(Rect{web.right() - inset - 3.0F * density_, y, 3.0F * density_, thumbHeight},
                        Color::rgba(83, 70, 58, 125), 1.5F * density_);
        canvas.popClip();
        canvas.popClip();
    }

    // 逻辑尺寸乘 density_ 后进入物理像素坐标系。下列节点指针借自 ViewGroup 持有的子树。
    float density_;
    svk::DrawerView* drawer_ = nullptr;
    RenderView* header_ = nullptr;
    RenderView* content_ = nullptr;
    // webViewport_ 对应正文裁剪区，两个 WebView 是随对应分页移动的平台组件描述节点。
    svk::ViewGroup* webViewport_ = nullptr;
    svk::WebView* newsWeb_ = nullptr;
    svk::WebView* favoritesWeb_ = nullptr;
    demo::AppTopBar* topBar_ = nullptr;
    std::array<Button*, kPageCount> tabs_{};

    // 最近一轮布局产出的 Scene 坐标，供命中、绘制和平台组件裁剪共用。
    Rect topBarFrame_;
    Rect headerFrame_;
    Rect tabFrame_;
    Rect contentFrame_;

    // Header 收缩量由各页共享。分页、页内偏移和惯性由独立模型保存，单位均为物理像素。
    std::array<svk::ScrollModel, kPageCount> contentOffsets_{};
    svk::PagerModel pager_{kPageCount};
    svk::FlingModel fling_;
    float resumeNewsOffset_ = 0.0F;
    float outerOffset_ = 0.0F;
    float entryRevealOffset_ = -1.0F;

    // 一次手势只锁定一种归属。start_ 用于方向判定和横拖，last_ 用于增量与速度采样。
    Gesture gesture_ = Gesture::None;
    Point start_;
    Point last_;
    // 按下时记录正文命中；分页起点由 PagerModel 保存。
    bool startInContent_ = false;
    bool startInTab_ = false;
    int startTab_ = -1;
    // 速度用物理像素每秒。横向向右为正，纵向以手指向上为正。
    float horizontalVelocity_ = 0.0F;
    float verticalVelocity_ = 0.0F;
    double lastEventTime_ = 0.0;

    // 最近一次帧或输入的时间，供不带时间参数的按钮及返回回调使用。
    double clockSeconds_ = 0.0;
};

LinkedScene::LinkedScene(float density) : Scene("linked") {
    auto drawer = std::make_unique<svk::DrawerView>(
        demo_ids::linkedDrawer, density, demo_ids::linkedDrawerTitle, "统一菜单");
    drawer->setBodyTopOffset(60.0F * density);
    drawer->addItem(demo_ids::linkedDrawerDualWeb, "双 Web",
                    [this, density] { navigateTo<DualWebScene>(density); });
    for (int index = 1; index < 4; ++index) {
        drawer->addItem(demo_ids::linkedDrawerItemBase + index,
                        "联动项 " + std::to_string(index + 1), {});
    }
    view_ = std::make_unique<LinkedView>(density, [this] { navigateBack(); }, *drawer);
    setDrawer(std::move(drawer));
    attachRoot(*view_);
}

LinkedScene::~LinkedScene() = default;
svk::View& LinkedScene::root() { return *view_; }
void LinkedScene::onPause() { view_->cancelMotion(); }
void LinkedScene::onFrame(double timeSeconds) { view_->advance(timeSeconds); }
void LinkedScene::drawOverlay(svk::Canvas& canvas) const { view_->drawOverlay(canvas); }
bool LinkedScene::needsFrame() const { return view_->needsFrame(); }
int LinkedScene::selectedPage() const { return view_->selectedPage(); }
float LinkedScene::pageProgress() const { return view_->pageProgress(); }
float LinkedScene::outerOffset() const { return view_->outerOffset(); }
float LinkedScene::entryRevealOffset() const { return view_->entryRevealOffset(); }
float LinkedScene::drawerProgress() const { return drawer()->progress(); }

} // namespace svkapp
