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

void WebView::setScrollOffset(float offset) {
    const float updated = std::max(0.0F, offset);
    if (scrollOffset_ == updated) return;
    scrollOffset_ = updated;
    markDirty(DirtyPlatform);
}

void WebView::collectWebComponents(std::vector<WebComponentDescriptor>& components,
                                   const Rect& clip) const {
    if (!visible() || frame().empty()) return;
    const float left = std::max(frame().left(), clip.left());
    const float top = std::max(frame().top(), clip.top());
    const float right = std::min(frame().right(), clip.right());
    const float bottom = std::min(frame().bottom(), clip.bottom());
    if (right <= left || bottom <= top) return;
    components.push_back(WebComponentDescriptor{
        id(), frame(), Rect{left, top, right - left, bottom - top}, scrollOffset_, html_});
}

} // namespace svk
