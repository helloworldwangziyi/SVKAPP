#include "svk/web_view.h"

#include <algorithm>
#include <utility>

namespace svk {

WebView::WebView(ViewId id, std::string html) : View(id), html_(std::move(html)) {
    markDirty(DirtyPlatform);
}

WebView::WebView(ViewId id, WebUrl url) : View(id), url_(std::move(url.value)) {
    markDirty(DirtyPlatform);
}

void WebView::setHtml(std::string html) {
    if (url_.empty() && html_ == html) return;
    url_.clear();
    html_ = std::move(html);
    markDirty(DirtyPlatform | DirtyPaint);
}

void WebView::setUrl(std::string url) {
    if (html_.empty() && url_ == url) return;
    html_.clear();
    url_ = std::move(url);
    markDirty(DirtyPlatform | DirtyPaint);
}

void WebView::setDocumentHeight(float height) {
    const float updated = std::max(0.0F, height);
    if (documentHeight_ == updated) return;
    documentHeight_ = updated;
    markDirty(DirtyPlatform);
}

void WebView::setScrollOffset(float offset) {
    const float updated = std::max(0.0F, offset);
    if (scrollOffset_ == updated) return;
    scrollOffset_ = updated;
    markDirty(DirtyWebScroll);
}

void WebView::setInputMode(WebInputMode mode) {
    if (inputMode_ == mode) return;
    inputMode_ = mode;
    markDirty(DirtyPlatform);
}

void WebView::collectWebComponents(std::vector<WebComponentDescriptor>& components,
                                   const Rect& clip) const {
    Rect visibleBounds;
    if (visible() && !clip.empty()) {
        const float left = std::max(frame().left(), clip.left());
        const float top = std::max(frame().top(), clip.top());
        const float right = std::min(frame().right(), clip.right());
        const float bottom = std::min(frame().bottom(), clip.bottom());
        visibleBounds = Rect{left, top, std::max(0.0F, right - left), std::max(0.0F, bottom - top)};
    }
    const float offset = documentHeight_ > 0.0F
        ? std::min(scrollOffset_, std::max(0.0F, documentHeight_ - frame().height))
        : scrollOffset_;
    components.push_back(WebComponentDescriptor{
        0, id(), frame(), visibleBounds, offset, html_, documentHeight_, background_.value, url_, inputMode_});
}

} // namespace svk
