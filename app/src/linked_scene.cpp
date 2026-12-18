#include "linked_scene.h"

#include "app_top_bar.h"
#include "demo_ids.h"
#include "demo_urls.h"
#include "dual_web_scene.h"

#include "svk/pager_view.h"
#include "svk/scroll_view.h"
#include "svk/web_view.h"

#include <algorithm>
#include <array>
#include <limits>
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
// 本地 Web 的高度以逻辑像素计，包含 64 的页首、28 张卡片及间距、24 的底部留白。
constexpr float kDocumentHeight = 64.0F + 28.0F * 54.0F + 24.0F;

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

std::unique_ptr<RenderView> makeCard(svk::ViewId id, std::string label, float density) {
    auto card = std::make_unique<RenderView>(id,
        [label = std::move(label), density](Canvas& canvas, const Rect& bounds) {
            canvas.drawRect(bounds, Color::rgba(255, 255, 255), 8.0F * density);
            canvas.drawText(Rect{bounds.x + 12.0F * density, bounds.y,
                                 std::max(0.0F, bounds.width - 24.0F * density), bounds.height},
                            label, Color::rgba(72, 79, 92), 15.0F * density);
    });
    card->layoutParams().width = Dimension::matchParent();
    card->layoutParams().height = Dimension::fixed(46.0F * density);
    return card;
}

} // namespace

// C 页只拥有 EntryReveal、共享 Header 的消费顺序和抽屉联动；通用容器由 core 推进。
class LinkedView final : public svk::ViewGroup {
public:
    LinkedView(float density, std::function<void()> onBack, svk::DrawerView& drawer)
        : ViewGroup(demo_ids::linkedRoot), density_(density), drawer_(&drawer) {
        layoutParams_.width = Dimension::matchParent();
        layoutParams_.height = Dimension::matchParent();
        background_ = Color::rgba(246, 247, 251);

        header_ = static_cast<RenderView*>(&addChild(std::make_unique<RenderView>(
            demo_ids::linkedHeader, [this](Canvas& canvas, const Rect& bounds) { drawHeader(canvas, bounds); })));
        auto pager = std::make_unique<svk::PagerView>(demo_ids::linkedPager, kPageCount);
        pager_ = pager.get();
        pager_->setOffscreenPageLimit(1);
        pager_->setOnPageChanged([this](int) { updateTabStyles(); });

        auto local = std::make_unique<svk::ListView>(
            demo_ids::linkedLocalList, demo_ids::linkedLocalItems, density_);
        pages_[0] = local.get();
        local->setBackground(Color::rgba(235, 243, 251));
        local->setPadding(svk::Insets{18.0F * density_, 0.0F, 18.0F * density_, 24.0F * density_});
        local->setSpacing(8.0F * density_);
        auto localTitle = std::make_unique<TextView>(
            demo_ids::linkedLocalTitle, "行情视图", 20.0F * density_);
        localTitle->layoutParams().width = Dimension::matchParent();
        localTitle->layoutParams().height = Dimension::fixed(64.0F * density_);
        localTitle->setTextColor(Color::rgba(42, 49, 64));
        localTitle->setBold(true);
        local->addItem(std::move(localTitle));
        for (int item = 0; item < 28; ++item) {
            local->addItem(makeCard(static_cast<svk::ViewId>(demo_ids::linkedCardBase + item),
                "行情视图 · 本地条目 " + std::to_string(item + 1), density_));
        }
        local->setScrollConsumer([this](svk::ScrollView& page, float delta) { return scrollBy(page, delta); });
        pager_->addPage(std::move(local));

        auto newsWeb = std::make_unique<svk::WebView>(
            demo_ids::linkedNewsWeb, svk::WebUrl{demo::kSn2701RankUrl});
        newsWeb_ = newsWeb.get();
        newsWeb_->layoutParams().width = Dimension::matchParent();
        newsWeb_->layoutParams().height = Dimension::matchParent();
        newsWeb_->setBackground(Color::rgba(248, 240, 231));
        auto newsPage = std::make_unique<svk::ScrollView>(
            demo_ids::linkedNewsPage, density_, std::move(newsWeb));
        pages_[kNewsPage] = newsPage.get();
        configureWebPage(*newsPage, Color::rgba(248, 240, 231), newsWeb_);
        pager_->addPage(std::move(newsPage));

        auto favoritesWeb = std::make_unique<svk::WebView>(demo_ids::linkedFavoritesWeb, makeFavoritesHtml());
        favoritesWeb_ = favoritesWeb.get();
        favoritesWeb_->layoutParams().width = Dimension::matchParent();
        favoritesWeb_->layoutParams().height = Dimension::matchParent();
        favoritesWeb_->setDocumentHeight(kDocumentHeight * density_);
        favoritesWeb_->setInputMode(svk::WebInputMode::Scene);
        favoritesWeb_->setBackground(Color::rgba(237, 247, 239));
        auto favoritesPage = std::make_unique<svk::ScrollView>(
            demo_ids::linkedFavoritesPage, density_, std::move(favoritesWeb));
        pages_[kFavoritesPage] = favoritesPage.get();
        configureWebPage(*favoritesPage, Color::rgba(237, 247, 239), favoritesWeb_);
        pager_->addPage(std::move(favoritesPage));
        addChild(std::move(pager));

        topBar_ = static_cast<demo::AppTopBar*>(&addChild(std::make_unique<demo::AppTopBar>(
            demo_ids::linkedTopBar, density_, demo_ids::linkedTitle, "多视图联动 C", demo_ids::linkedBack, "返回",
            std::move(onBack), demo_ids::linkedMenu, "菜单",
            [this] { drawer_->toggle(clockSeconds_); }, 1.0F)));

        const std::array<const char*, kPageCount> tabs{"行情", "资讯", "自选"};
        for (int index = 0; index < kPageCount; ++index) {
            auto tab = std::make_unique<Button>(
                static_cast<svk::ViewId>(demo_ids::linkedTabBase + index), tabs[index], 15.0F * density_);
            tab->setCornerRadius(8.0F * density_);
            tab->setOnClick([this, index] { pager_->animateToPage(index, clockSeconds_); });
            tabs_[index] = static_cast<Button*>(&addChild(std::move(tab)));
        }
        // 进入 C 页时 Header 已收起，Tab 停在安全区底部，正文从屏幕外开始。
        outerOffset_ = maxOuterOffset();
        updateTabStyles();
    }

    Size measure(const svk::Constraints& constraints) override {
        measuredSize_ = Size{constraints.maxWidth, constraints.maxHeight};
        pager_->measure(svk::Constraints{constraints.maxWidth, constraints.maxWidth, 0.0F,
                                    std::numeric_limits<float>::infinity()});
        return measuredSize_;
    }

    // frame 由 Application 按安全区约束提供；这里只派生 C 页特有的区域关系。
    void layout(const Rect& frame) override {
        // frame 是 Application 传入的安全区，使用宿主绝对坐标；先保存为整个 C 页根节点的边界。
        View::layout(frame);

        // Header 的收起距离只允许在完全展开 0 与完全收起 maxOuterOffset() 之间，
        // 防止滚动或尺寸变化把 Header 移到设计范围之外。
        outerOffset_ = svk::clamp(outerOffset_, 0.0F, maxOuterOffset());

        // TopBar 和 Header 使用固定高度；正文不预设高度，稍后占据 Tab 下方的剩余空间。
        const float topHeight = 60.0F * density_;
        const float headerHeight = 170.0F * density_;
        const float tabHeight = 50.0F * density_;

        // 抽屉占页面宽度的 34%，正文只跟随其中 20% 的位移，形成较弱的横向视差。
        const float drawerWidth = frame_.width * 0.34F;
        // 首次布局时把入场偏移初始化为根视图高度减去 TopBar、Tab 的高度，
        // 使 Header 收起时 Tab 恰好停在根视图底部；之后只读取并钳制滚动产生的新值。
        const float revealOffset = ensureEntryRevealOffset();
        // 抽屉完全打开时主内容左移页面宽度的 34% * 20% = 6.8%，关闭时为 0。
        const float mainShift = -drawerWidth * drawer_->progress() * 0.20F;

        // TopBar 始终固定在安全区顶部，不应用 Header 的纵向偏移或抽屉的横向偏移。
        topBarFrame_ = Rect{frame_.x, frame_.y, frame_.width, topHeight};

        // Header 位于 TopBar 下方；outerOffset_ 越大，Header 越向上收起。
        // 完全收起时其底边与 TopBar 底边重合，其余部分位于安全区上方并被裁剪。
        const Rect headerFrame{
            frame_.x + mainShift,
            topBarFrame_.bottom() - outerOffset_,
            frame_.width,
            headerHeight,
        };

        // 整个 Tab 条紧跟 Header 底边，同时叠加首次进入页面的纵向偏移。
        // Header 展开或收起时 Tab 随之移动；revealOffset 上滑归零后，Tab 到达正常位置。
        tabFrame_ = Rect{frame_.x + mainShift, headerFrame.bottom() + revealOffset, frame_.width, tabHeight};

        // PagerView 的可见正文区域：横向随抽屉联动，纵向紧跟 Tab 并延伸到根视图底部。
        // 各页实际视口高度由 scrollViewportHeight() 固定；Header 展开压缩可见区域时由
        // PagerView 统一裁剪，避免平台 Web 在联动过程中反复改变视口高度。
        contentFrame_ = Rect{
            // 与 Header、Tab 使用相同的横向偏移，抽屉打开时正文一起左移。
            frame_.x + mainShift,
            // 正文从整个 Tab 条的底边开始，Header 或入场偏移改变时随 Tab 一起移动。
            tabFrame_.bottom(),
            // 正文与根视图等宽，PagerView 再以此宽度横向排列三个页面。
            frame_.width,
            // 可见高度为 Tab 底部到根视图底部的剩余空间；首次进入时 Tab 位于底部，
            // 正文高度为 0。钳制下界避免 Tab 超出根视图后产生负高度。
            std::max(0.0F, frame_.bottom() - tabFrame_.bottom()),
        };

        // 将前面计算的绝对坐标写入 Header；其 drawHeader() 后续直接使用这个边界绘制。
        header_->layout(headerFrame);

        // 抽屉打开后切断资讯 Web 与 C 页的协调滚动，改由 Scene/抽屉统一处理输入；
        // 抽屉完全关闭后恢复页内滚动与外层 Header 的联动。
        newsWeb_->setInputMode(drawer_->progress() > 0.0001F ? svk::WebInputMode::Scene
                                                             : svk::WebInputMode::Coordinated);

        // 两个 Web 页在布局前同步最新文档高度，供 ScrollModel 计算最大内部滚动距离；
        // 这里设置的是可滚动内容范围，不是平台 Web 的可见视口高度。
        pages_[kNewsPage]->setContentExtent(newsWeb_->documentHeight());
        pages_[kFavoritesPage]->setContentExtent(favoritesWeb_->documentHeight());

        // 三页统一使用 Header 完全收起时的视口高度，即根视图去掉 TopBar 和 Tab 后的高度。
        // contentFrame_ 变矮只改变 PagerView 的可见范围，不改变列表或平台 Web 的实际布局高度。
        for (svk::ScrollView* page : pages_) page->layoutParams().height = Dimension::fixed(scrollViewportHeight());

        // PagerView 使用 contentFrame_ 作为可见区域，并按横向翻页进度排列行情、资讯、自选三页，
        // 每页宽度等于 contentFrame_.width，高度使用上面设置的固定值，超出部分统一裁剪。
        pager_->layout(contentFrame_);

        // 将整个 TopBar 的边界交给 AppTopBar，由其继续布局返回按钮、居中标题和菜单按钮。
        topBar_->layout(topBarFrame_);

        // 三个 Tab 按钮平分整个 Tab 条的宽度，每个按钮四周内缩 5dp，形成按钮之间的间距。
        const float tabWidth = tabFrame_.width / static_cast<float>(kPageCount);
        for (int index = 0; index < kPageCount; ++index) {
            tabs_[index]->layout(Rect{
                // x 为 Tab 条左边加上前面各等分区域的宽度，再右移 5dp。
                tabFrame_.x + tabWidth * static_cast<float>(index) + 5.0F * density_,
                // y 相对整个 Tab 条顶部内缩 5dp，三个按钮始终处于同一水平线上。
                tabFrame_.y + 5.0F * density_,
                // 每个等分区域左右各留 5dp，因此按钮宽度减去 10dp。
                tabWidth - 10.0F * density_,
                // 整个 Tab 条高 50dp，上下各留 5dp 后按钮高度为 40dp。
                tabFrame_.height - 10.0F * density_,
            });
        }
    }

    bool acceptsInput() const override { return true; }

    bool onInterceptPointerEvent(const PointerEvent& event) override {
        if (event.action == PointerAction::Down) {
            revealGestureFromTab_ = entryRevealOffset_ > 0.0001F && tabFrame_.contains(event.position);
        }
        // 点击始终留给 Tab Button；只有纵向位移越阈值后，根节点才接管展开手势。
        return event.action == PointerAction::Move && revealGestureFromTab_ &&
            event.axis == svk::DragAxis::Vertical;
    }

    bool onPointerEvent(const PointerEvent& event) override {
        clockSeconds_ = event.timeSeconds;
        if (event.action == PointerAction::Down && event.position.y < topBarFrame_.bottom()) return false;
        // Header 等空白区域复用当前页的通用纵向手势，正文内由命中节点直接处理。
        return pages_[currentPage()]->onPointerEvent(event);
    }

    void advanceFrame(double timeSeconds) override {
        clockSeconds_ = timeSeconds;
        ViewGroup::advanceFrame(timeSeconds);
    }

    int selectedPage() const { return pager_->selectedPage(); }
    float pageProgress() const { return pager_->progress(); }
    float outerOffset() const { return outerOffset_; }
    float drawerProgress() const { return drawer_->progress(); }
    float entryRevealOffset() const { return entryRevealOffset_; }

private:
    void configureWebPage(svk::ScrollView& page, Color color, svk::WebView* web) {
        page.setBackground(color);
        page.setContentScrollMode(svk::ScrollContentMode::ViewportOffset);
        page.setScrollbarVisible(true);
        page.setFlingConfig(3.0F, 4500.0F * density_);
        page.setOnOffsetChanged([web](float offset) { web->setScrollOffset(offset); });
        page.setScrollConsumer([this](svk::ScrollView& source, float delta) { return scrollBy(source, delta); });
    }

    int currentPage() const { return pager_->selectedPage(); }
    float maxOuterOffset() const { return 170.0F * density_; }
    float maxEntryRevealOffset() const {
        return std::max(0.0F, frame_.height - 60.0F * density_ - 50.0F * density_);
    }
    float ensureEntryRevealOffset() {
        if (entryRevealOffset_ < 0.0F) entryRevealOffset_ = maxEntryRevealOffset();
        entryRevealOffset_ = svk::clamp(entryRevealOffset_, 0.0F, maxEntryRevealOffset());
        return entryRevealOffset_;
    }
    float scrollViewportHeight() const {
        return std::max(0.0F, frame_.bottom() - topBarFrame_.bottom() - tabFrame_.height);
    }

    // delta 为手指上滑的正物理像素；core 容器调用此产品策略协调两层偏移。
    bool scrollBy(svk::ScrollView& page, float delta) {
        const float previousOuter = outerOffset_;
        const float previousReveal = entryRevealOffset_;
        const float previousInner = page.offset();
        if (delta > 0.0F) {
            entryRevealOffset_ = std::max(0.0F, previousReveal - delta);
            const float remaining = delta - (previousReveal - entryRevealOffset_);
            outerOffset_ = std::min(maxOuterOffset(), previousOuter + remaining);
            page.scrollContentBy(remaining - (outerOffset_ - previousOuter));
        } else if (previousReveal > 0.0F) {
            entryRevealOffset_ = std::min(maxEntryRevealOffset(), previousReveal - delta);
        } else {
            page.scrollContentBy(delta);
            outerOffset_ = std::max(0.0F, previousOuter + (delta - (page.offset() - previousInner)));
        }
        if (entryRevealOffset_ == previousReveal && outerOffset_ == previousOuter &&
            page.offset() == previousInner) return false;
        if (entryRevealOffset_ != previousReveal || outerOffset_ != previousOuter) {
            markDirty(DirtyLayout | DirtyPaint);
        }
        return true;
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

    float density_;
    svk::DrawerView* drawer_ = nullptr;
    RenderView* header_ = nullptr;
    svk::PagerView* pager_ = nullptr;
    std::array<svk::ScrollView*, kPageCount> pages_{};
    svk::WebView* newsWeb_ = nullptr;
    svk::WebView* favoritesWeb_ = nullptr;
    demo::AppTopBar* topBar_ = nullptr;
    std::array<Button*, kPageCount> tabs_{};

    Rect topBarFrame_;
    Rect tabFrame_;
    Rect contentFrame_;
    bool revealGestureFromTab_ = false;
    float outerOffset_ = 0.0F;
    float entryRevealOffset_ = -1.0F;
    double clockSeconds_ = 0.0;
};

LinkedScene::LinkedScene(float density) : Scene("linked") {
    auto drawer = std::make_unique<svk::DrawerView>(
        demo_ids::linkedDrawer, density, demo_ids::linkedDrawerTitle, "统一菜单");
    drawer->setBodyTopOffset(60.0F * density);
    drawer->addItem(demo_ids::linkedDrawerDualWeb, "线上 WebView",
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
int LinkedScene::selectedPage() const { return view_->selectedPage(); }
float LinkedScene::pageProgress() const { return view_->pageProgress(); }
float LinkedScene::outerOffset() const { return view_->outerOffset(); }
float LinkedScene::entryRevealOffset() const { return view_->entryRevealOffset(); }
float LinkedScene::drawerProgress() const { return drawer()->progress(); }

} // namespace svkapp
