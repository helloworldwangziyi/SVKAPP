#pragma once

#include "svk/view.h"

namespace svkapp::demo_ids {

// Demo 内稳定的节点语义身份，可隐式转换为框架 ViewId 并支持连续 ID 区间计算。
// 这些值不表示布局位置、Route 身份或对象地址；节点重建后仍可用于查找和平台实例匹配。
enum DemoViewId : svk::ViewId {
    // A 首页：根节点、交互控件和只读内容。
    homeRoot = 1000,
    homeIncrement = 1001,
    homeDetail = 1002,
    homeLinked = 1003,
    homeStatus = 1004,
    homeTitle = 1010,
    homeSubtitle = 1011,
    homeSpacer = 1012,
    homeFooter = 1013,

    // B 详情页。
    detailRoot = 2000,
    detailBack = 2001,
    detailTitle = 2010,
    detailBody = 2011,
    detailSpacer = 2012,

    // C 联动页：导航、抽屉、分页和平台组件分别使用独立语义。
    linkedRoot = 3000,
    linkedBack = 3001,
    linkedMenu = 3002,
    linkedNewsWeb = 3003,
    linkedFavoritesWeb = 3004,
    linkedTopBar = 3005,
    linkedDrawerTitle = 3006,
    linkedDrawer = 3007,
    linkedDrawerDualWeb = 3008,
    linkedHeader = 3010,
    linkedPager = 3011,
    linkedTitle = 3012,
    linkedLocalList = 3030,
    linkedLocalItems = 3031,
    linkedLocalTitle = 3032,
    linkedNewsPage = 3040,
    linkedFavoritesPage = 3041,
    linkedTabBase = 3100,
    linkedDrawerItemBase = 3200,
    linkedCardBase = 3300,

    // D 全宽线上 Web 页。
    dualWebRoot = 4000,
    dualWebBack = 4001,
    dualWebLeft = 4002,
    dualWebTitle = 4004,
    dualWebBody = 4005,
    dualWebTopBar = 4006,
};

} // namespace svkapp::demo_ids
