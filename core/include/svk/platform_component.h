#pragma once

#include "svk/geometry.h"

#include <cstdint>
#include <string>

namespace svk {

// 一帧内有效的 Web 组件快照；字符串和几何由描述自有，平台在 UI 线程读取。
struct WebComponentDescriptor {
    uint64_t viewId = 0;
    Rect bounds;
    Rect clipBounds;
    float scrollY = 0.0F;
    std::string html;
    // 文档高度为 0 时使用系统 Web 的视口滚动。已知且有界的文档可直接平移整个排版结果。
    float documentHeight = 0.0F;
    uint32_t background = 0;
    // 非空时由平台加载远程 URL，html 为空；两种来源互斥。
    std::string url;

    bool visible() const { return !clipBounds.empty(); }
    Rect renderBounds() const {
        if (documentHeight <= 0.0F) return bounds;
        return Rect{bounds.x, bounds.y - scrollY, bounds.width, std::max(bounds.height, documentHeight)};
    }
    float nativeScrollY() const { return documentHeight > 0.0F ? 0.0F : scrollY; }
};

} // namespace svk
