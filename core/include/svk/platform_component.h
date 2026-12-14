#pragma once

#include "svk/geometry.h"

#include <cstdint>
#include <string>

namespace svk {

// 平台按 Down 所在帧选择入口。独立网页、参与联动的网页、由 Scene 覆盖的区域分别处理。
enum class WebInputMode { Native = 0, Coordinated = 1, Scene = 2 };

// 一帧内有效的 Web 组件快照；字符串和几何由描述自有，平台在 UI 线程读取。
struct WebComponentDescriptor {
    uint64_t viewId = 0;
    Rect bounds;
    Rect clipBounds;
    float scrollY = 0.0F;
    std::string html;
    // 已知高度同时限制 core 的滚动范围；本地文档平移整页，URL 文档使用系统内部滚动。
    float documentHeight = 0.0F;
    uint32_t background = 0;
    // 非空时由平台加载远程 URL，html 为空；两种来源互斥。
    std::string url;
    WebInputMode inputMode = WebInputMode::Native;

    bool visible() const { return !clipBounds.empty(); }
    bool usesDocumentTranslation() const { return documentHeight > 0.0F && url.empty(); }
    Rect renderBounds() const {
        if (!usesDocumentTranslation()) return bounds;
        return Rect{bounds.x, bounds.y - scrollY, bounds.width, std::max(bounds.height, documentHeight)};
    }
    float nativeScrollY() const { return usesDocumentTranslation() ? 0.0F : scrollY; }
};

} // namespace svk
