# SVKApp

SVKApp 是一个计划跨三个平台的全新 App 框架与示例工程。框架以**完整界面 Scene**作为最小导航单位，在 Scene 内提供自绘 View 的组合、布局、联动、输入分发和绘制能力，并在 App 启动后提供独立导航栈。

## 当前状态

已实现第一版 C++ core、共享 `createApplication()`、A/B/C/D Demo 页面和双端平台宿主：

- A：自绘首页，本地状态和两个导航 Button。
- B：自绘详情，支持 Button 和系统返回，A 的状态在返回后保留。
- C：多 View 联动页，包含 Header 收缩、三页分页、纵向滚动、惯性和右侧菜单；进入时 Tab 与正文位于屏幕下方，只显示 Tab，向上拖动后正文拉入顶部；资讯页加载线上沪锡 2701 持仓排行，自选页使用本地 HTML WebView，行情页保持自绘。
- D：由 C 页菜单第一项进入，顶栏下方全宽展示同一线上排行 WebView；支持 Button 和系统返回，返回 C 后保留菜单现场。
- Host：直接运行同一套 C++ 页面，覆盖布局、点击取消、多指、导航恢复和 C/D 页交互。
- Android：Kotlin Activity + JNI + Canvas 软件后端，输入和生命周期转发到 C++；真机已验证 A/B/C、状态恢复、菜单、分页、滚动、前后台及连续 20 次 A/B 往返。
- 鸿蒙：ArkTS Ability/Canvas/Web + N-API，使用 `LengthMetricsUnit.PX` 和 `displaySync` 执行同一套 C++ 绘制和交互逻辑；Mate 60 Pro 真机已验证资讯 Web、滚动、分页、菜单连续开关、返回和前后台恢复；C 页线上排行已验证图表加载与滚动至第 20 名，D 页已验证从 C 菜单进入、线上 Web 展示和 Button 返回。

当前已实现 Android、鸿蒙双端构建链路。C 页由 C++ 统一锁定手势方向。资讯图表保留点击和横滑，普通区域横滑分页，纵拖依次联动 Header 与正文。双端按同一帧的几何裁剪网页，线上资讯用固定视口滚动，本地自选使用整页平移。D 页验证全宽 Web 组件的布局与独立实例管理。其他 Scene 同样可以创建一个或多个 `svk::WebView`，复用平台实例的创建和生命周期管理。第三平台、GPU/Vulkan 和多物理 Surface 尚未实现。设备验证结果与未验证事项在当次交付摘要中明确记录，不把构建成功等同于真机通过。

平台 Web 资源按 Route 生命周期管理：Push 到目标位置含可见 Web 节点的新 Route 时，先进入准备阶段，由宿主隐藏创建并按 `preload` 描述开始加载，确认后（或 300ms 超时后）才启动 240ms 转场；仍留在导航栈中的被覆盖 Route 保留已创建的 Web 实例，Pop 返回时直接复用，不再重新加载。该路径已在 Android 真机验证 C/D 往返和重复进入。

页面组合已提取 `Column`、`Row`、`Stack` 和 app 共享 `AppTopBar`，D 页通过全宽正文承载一个线上 Web。C 页的分页、偏移边界和惯性分别由 core 的 `PagerModel`、`ScrollModel`、`FlingModel` 提供，EntryReveal、Header 联动和 Web 手势归属仍作为 C 页策略保留。`PagerView` 默认懒加载平台组件，可通过 `setOffscreenPageLimit()` 有界预取相邻页的隐藏 Web；C 页预取一页，输入分发保证 Tab 点击与父容器拖动拦截互不混用。抽屉由 Scene 级 `DrawerView` 统一处理，C 页只声明位置、顶部偏移、标题和菜单项。

设计与实施文档：

- [产品需求与边界](docs/product-requirements.md)
- [总体架构](docs/architecture.md)
- [首个完整 Demo 的实施路线与验收标准](docs/demo-roadmap.md)
- [实施前技术决策](docs/technical-decisions.md)

## 已确定的立项原则

1. 这是全新工程，不基于旧 `SVK` demo 创建。
2. 不复制或依赖旧工程的源码、头文件、CMake、平台宿主、构建产物和第三方代码，不将旧工程作为 Git submodule。
3. 旧工程只用于观察目标界面的布局与交互效果，不构成 API、实现或兼容性约束。
4. 新框架从 `Application → Scene → ViewTree → Render/Platform` 出发，而不是从 Surface API 向上扩展。
5. 自绘 Button 等 View 必须能接收点击等输入并发起页面导航。
6. 目标场景中的多视图布局、滚动、分页、联动和菜单在新框架中重新实现。
7. 首个完整 Demo 使用确定性本地数据，先验证完整交互链路，不以静态画面或空工程冒充完成。
8. 最终目标是三个平台运行同一套 C++ 页面与交互逻辑；平台差异由各自宿主和渲染后端承担。
9. 除平台适配层外，应用入口、Scene、View、输入、导航和业务实现只有一份 C++。双端调用同一个 C++ `createApplication()`，不分别实现业务启动流程。
10. 操作系统原生引导入口不属于公共应用入口：平台层使用各端原生实现，Android 采用 Kotlin Activity、系统 View 与 JNI，鸿蒙采用 ArkTS Ability/XComponent 与 C++ N-API；XML/JSON5 配置仍由平台构建保留。

## 构建与验证

Host：

```bash
cmake -S . -B build/host
cmake --build build/host
ctest --test-dir build/host --output-on-failure
```

Android：

```bash
cd platform/android
export JAVA_HOME=/Users/wangziyi/Library/Java/JavaVirtualMachines/jbr-17.0.14/Contents/Home
export ANDROID_HOME=/Users/wangziyi/Library/Android/sdk
./gradlew assembleDebug lintDebug --no-daemon
```

APK 输出为 `platform/android/app/build/outputs/apk/debug/app-debug.apk`。Android 设备连接后使用 `adb install -r` 安装。

鸿蒙：

```bash
cd platform/harmony
export DEVECO_SDK_HOME=/Applications/DevEco-Studio.app/Contents/sdk
export JAVA_HOME=/Applications/DevEco-Studio.app/Contents/jbr/Contents/Home
/Applications/DevEco-Studio.app/Contents/tools/hvigor/bin/hvigorw assembleHap --no-daemon
```

配置有效调试签名后，HAP 输出为 `platform/harmony/entry/build/default/outputs/default/entry-default-signed.hap`；无签名配置时输出 `entry-default-unsigned.hap`。当前 `default` 产品已关联本机调试签名，可通过脚本安装和启动：

```bash
hdc install -r platform/harmony/entry/build/default/outputs/default/entry-default-signed.hap
hdc shell aa start -a EntryAbility -b com.svkapp.demo
```

更换设备或签名失效时，需通过 DevEco/Huawei 为 `com.svkapp.demo` 和新设备重新配置；公共 OpenHarmony 调试 Profile 的本地校验通过不等于商用设备会接受。

主要源码：

```text
app/
  src/create_application.cpp  唯一应用入口，只创建 Application 和 A 首页
  src/home_scene.h/.cpp       A 首页及本地状态
  src/detail_scene.h/.cpp     B 详情页
  src/linked_scene.h/.cpp     C 联动页、资讯/自选 HTML 和共享交互状态
  src/dual_web_scene.h/.cpp   D 顶栏与全宽线上 WebView
core/                        Canvas、ViewTree、Web 组件描述、输入、Scene 和 Navigator
platform/android/            Kotlin 宿主、JNI、Canvas 后端、WebView 和 Android 构建
platform/harmony/            ArkTS 宿主、N-API、PX Canvas 后端、Web 组件和 HAP 构建
tests/                       共享核心与页面行为回归
```

A 页按钮通过 `navigateTo<DetailScene>(density)`、`navigateTo<LinkedScene>(density)` 提交导航，C 页菜单第一项通过 `navigateTo<DualWebScene>(density)` 进入 D；B/C/D 通过 `navigateBack()` 返回，Route 栈仍由 core 的 Navigator 唯一持有。Push/Pop 使用 core 单时钟驱动的 240ms 全宽滑动转场，Canvas、Overlay 和系统 Web 共用同一进度，转场结束后恢复目标页面输入。

## 项目名称与位置

- 项目名：`SVKApp`
- 本机位置：`/Users/wangziyi/project/SVKApp`
- 旧参考工程：`/Users/wangziyi/project/SVK`，只读参考，不是本项目的依赖。

## 下一步

下一步在双端补充转场中前后台、尺寸变化、系统返回和连续 20 次导航的设备回归；多物理 Surface、自绘 Vulkan 和第三平台分别评审，不由当前软件后端推导为已支持。
