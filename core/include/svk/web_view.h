#pragma once

#include "svk/view.h"

#include <string>
#include <vector>

namespace svk {

// 用独立类型避免远程 URL 被误认为本地 HTML。
struct WebUrl {
    std::string value;
};

// WebView 由 Scene 的 ViewTree 持有。平台只读取每帧描述，按 Route 和 View 身份维护系统实例。
// 以下接口仅在 UI 线程调用，layout() 提供视口位置和大小，父 ViewGroup 提供裁剪边界。
class WebView final : public View {
public:
    WebView(ViewId id, std::string html);
    WebView(ViewId id, WebUrl url);

    // HTML 与 URL 来源互斥；切换来源在下一帧快照生效，由平台执行实际加载。
    void setHtml(std::string html);
    void setUrl(std::string url);
    // 完整排版高度使用物理像素。本地文档设置后启用整页平移，URL 文档保留系统内部滚动。
    // 内容尺寸变化时与 setHtml() 或 setUrl() 同批更新，取下一帧快照时生效。
    void setDocumentHeight(float height);
    // offset 为非负物理像素；已知文档高度会限制输出的可滚动范围。
    void setScrollOffset(float offset);
    // UI 线程在布局或输入策略变化时设置，下一帧起只影响新按下的手势。
    void setInputMode(WebInputMode mode);
    const std::string& html() const { return html_; }
    const std::string& url() const { return url_; }
    float scrollOffset() const { return scrollOffset_; }
    float documentHeight() const { return documentHeight_; }

    void collectWebComponents(std::vector<WebComponentDescriptor>& components,
                              const Rect& clip) const override;

private:
    std::string html_;
    std::string url_;
    float scrollOffset_ = 0.0F;
    float documentHeight_ = 0.0F;
    WebInputMode inputMode_ = WebInputMode::Native;
};

} // namespace svk
