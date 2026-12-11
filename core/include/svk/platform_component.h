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
};

} // namespace svk
