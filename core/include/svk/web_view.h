#pragma once

#include "svk/view.h"

#include <string>
#include <vector>

namespace svk {

// WebView 只保存平台无关内容；系统 Web 实例由平台宿主按描述创建和销毁。
class WebView final : public View {
public:
    WebView(ViewId id, std::string html);

    void setHtml(std::string html);
    void setScrollOffset(float offset);
    const std::string& html() const { return html_; }
    float scrollOffset() const { return scrollOffset_; }

    void collectWebComponents(std::vector<WebComponentDescriptor>& components,
                              const Rect& clip) const override;

private:
    std::string html_;
    float scrollOffset_ = 0.0F;
};

} // namespace svk
