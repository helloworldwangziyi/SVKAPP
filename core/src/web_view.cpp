#include "svk/web_view.h"

#include <algorithm>
#include <utility>

namespace svk {

WebView::WebView(ViewId id, std::string html) : View(id), html_(std::move(html)) {
    markDirty(DirtyPlatform);
}

void WebView::setHtml(std::string html) {
    if (html_ == html) return;
    html_ = std::move(html);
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
        id(), frame(), visibleBounds, offset, html_, documentHeight_, background_.value});
}

} // namespace svk
