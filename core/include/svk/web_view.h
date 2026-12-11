#pragma once

#include "svk/view.h"

#include <string>
#include <vector>

namespace svk {

// WebView 由 Scene 的 ViewTree 持有。平台只读取每帧描述，按 Route 和 View 身份维护系统实例。
// 以下接口仅在 UI 线程调用，layout() 提供视口位置和大小，父 ViewGroup 提供裁剪边界。
class WebView final : public View {
public:
    WebView(ViewId id, std::string html);

    void setHtml(std::string html);
    // 固定长度的本地文档可提供完整排版高度（物理像素），启用文档平移。传 0 恢复系统滚动。
    // 内容尺寸变化时与 setHtml() 同批更新，取下一帧快照时生效。
    void setDocumentHeight(float height);
    // offset 为非负物理像素；文档平移时输出会限制在可滚动范围内。
    void setScrollOffset(float offset);
    const std::string& html() const { return html_; }
    float scrollOffset() const { return scrollOffset_; }

    void collectWebComponents(std::vector<WebComponentDescriptor>& components,
                              const Rect& clip) const override;

private:
    std::string html_;
    float scrollOffset_ = 0.0F;
    float documentHeight_ = 0.0F;
};

} // namespace svk
