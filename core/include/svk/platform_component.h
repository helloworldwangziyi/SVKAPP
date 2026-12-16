#pragma once

#include "svk/geometry.h"

#include <cstdint>
#include <string>

namespace svk {

// 平台按 Down 所在帧选择入口：Native 由网页独占，Coordinated 在网页与 Scene 间判决，
// Scene 完全交给 ViewTree。模式变化只影响之后的新手势，不改写现有会话。
enum class WebInputMode { Native = 0, Coordinated = 1, Scene = 2 };

// 一帧内有效的 Web 组件快照；字符串和几何由描述自有，平台在 UI 线程读取。
// bounds、clipBounds 均使用固定宿主坐标；平台据此更新系统组件，而不是另算一套布局。
struct WebComponentDescriptor {
    // Route 与 View 共同标识实例；转场中不同 Route 可以使用相同 ViewId。
    uint64_t routeId = 0;
    uint64_t viewId = 0;
    // 未应用整页平移前的逻辑视口。
    Rect bounds;
    // 与全部祖先裁剪相交后的可见范围；为空时仍保留描述，供平台复用已创建实例。
    Rect clipBounds;
    float scrollY = 0.0F;
    std::string html;
    // 已知高度同时限制 core 的滚动范围；本地文档平移整页，URL 文档使用系统内部滚动。
    float documentHeight = 0.0F;
    uint32_t background = 0;
    // 非空时由平台加载远程 URL，html 为空；两种来源互斥。
    std::string url;
    WebInputMode inputMode = WebInputMode::Native;
    // 转场门控只禁止新输入，不改变 inputMode，避免平台按临时状态重配网页手势。
    bool inputEnabled = true;
    // 通用隐藏准备：平台按 bounds 创建实例并加载来源，但不得显示或接收输入。
    // 容器可在节点被裁剪时设置；下一帧不再需要准备或已经可见时清除。
    bool preload = false;
    // Route 转场确认的专用子集。只有该字段允许触发宿主 prepared 回调并解除导航等待；
    // 页内 Pager 预取只设置 preload，不得推进 Route 状态机。
    bool transitionPreload = false;

    bool visible() const { return !clipBounds.empty(); }
    // 已知完整高度的本地文档移动整个 WebView；URL 文档保持视口位置并滚动系统内部内容。
    bool usesDocumentTranslation() const { return documentHeight > 0.0F && url.empty(); }
    // 实际提交给平台的物理几何，包含本地文档平移和完整排版高度。
    Rect renderBounds() const {
        if (!usesDocumentTranslation()) return bounds;
        return Rect{bounds.x, bounds.y - scrollY, bounds.width, std::max(bounds.height, documentHeight)};
    }
    float nativeScrollY() const { return usesDocumentTranslation() ? 0.0F : scrollY; }
};

} // namespace svk
