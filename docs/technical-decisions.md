# 实施前技术决策

本文记录会阻塞新项目实现的技术选择。未决项是真实缺口，不在编码时悄悄沿用旧工程方案。

## 1. 已确定

| 项目 | 决策 |
| --- | --- |
| 工程关系 | 全新独立工程，不复制或依赖旧 `SVK` |
| 公共页面逻辑 | 除平台适配层外，全部使用同一份 C++ |
| 公共应用入口 | 双端调用同一个 C++ `createApplication()`，不分别实现业务启动流程 |
| 操作系统引导壳 | 允许平台不同；Android Kotlin Activity + JNI，鸿蒙 ArkTS + N-API，均只做平台适配 |
| 平台层语言 | Android 使用 Kotlin，鸿蒙使用 ArkTS；第三端确认后使用其原生宿主语言 |
| C++/Android 构建基线 | C++17；AGP 8.5.2、Kotlin 2.0.0、Gradle 8.9、JDK 17、NDK 26.1.10909125 |
| Android SDK 基线 | minSdk 26、compileSdk/targetSdk 34，首个 ABI 为 arm64-v8a |
| Android 首发渲染 | Kotlin Canvas 软件后端执行 C++ 绘制命令；不代表 GPU/Vulkan 后端已完成 |
| 鸿蒙构建与渲染 | DevEco SDK 5.0.5/API 17、C++17、ArkTS + N-API、Canvas `LengthMetricsUnit.PX` |
| 最小导航单位 | 完整 Scene 对应的 Route |
| 页内结构 | 最小持久 ViewTree |
| 普通控件 | 自绘 View，不逐一创建系统 View/Surface |
| Demo 数据 | 自绘与本地条目使用确定性数据，指定排行 Web 页面使用线上 URL |
| 首个 Demo 页面 | 自绘首页 A、自绘详情 B、重新实现的多视图联动页 C |
| 平台数量 | 三个；Android、鸿蒙已讨论，第三端待确认 |

## 2. 编码前必须确认

### 2.1 第三平台与设备矩阵

- 第三个操作系统及最低系统版本。
- Android、鸿蒙和第三端的首批验证设备/模拟器。
- 首发实现平台。建议先 Android，再鸿蒙，再第三端，但最终完成标准仍是三端。
- 手机横竖屏、折叠屏或桌面窗口是否属于首个 Demo 范围。

### 2.2 渲染与窗口后端

双端首发均已选择软件参考后端：C++ Canvas 只生成矩形、单行文本、线段和裁剪命令。Android 由 Kotlin `CanvasRenderer` 使用系统 `Canvas/Paint` 执行；鸿蒙由 ArkTS `CanvasRenderingContext2D` 以 `LengthMetricsUnit.PX` 执行。它们用于先验证 ViewTree、输入、导航和联动语义，不包含自研 Vulkan、独立 GPU 渲染线程或复杂文字排版。

- 第三平台的实际后端仍需选择与验证，不能从双端 Canvas 推导其 GPU 能力。
- 如果第三端是 iOS，必须单独评估 Metal 等后端，不能默认 Vulkan-only。
- Android 与鸿蒙 C/D 页均已增加本地 HTML 与远程 URL WebView 原型，用于验证自绘内容与系统组件的布局、输入和生命周期边界；当前不包含多个物理 Surface，双端设备行为分别验证。
- 首版只保留 Demo 所需图元，不提前建设通用 RHI。

### 2.3 双端入口、平台宿主与构建

入口结论分为两层：

- **可以做到**：应用创建入口及之后的所有公共实现只有一份 C++，双端调用同一个 `createApplication()`。
- **不能按字面做到**：两个操作系统从第一条原生回调起就是同一个函数，并且完全不需要平台声明。Android 与鸿蒙的系统加载模型、回调签名和窗口创建方式不同。

双端平台引导和构建链路已经建立；实际启动、命中和生命周期仍需各自真机验证：

- Android 平台层确定使用 Kotlin，采用 `android.app.Activity`、SurfaceView/ViewGroup 等系统 View 和 JNI 调用公共 `createApplication()`。不再以“无自定义 Java/Kotlin”或 NativeActivity 为约束；Kotlin 负责系统对象、视图组合、输入、安全区、生命周期和系统能力，不能进入公共页面、导航或业务层。第一版优先直接使用系统 Activity，避免为 AppCompat 引入非必要依赖。
- 鸿蒙按当前公开的 Stage/UIAbility、ArkUI/XComponent 和 Node-API 模型，保留最薄 `EntryAbility`、根页面/XComponent 与 N-API 适配。ArkTS 只加载原生宿主并转发生命周期，C++ 应用入口不能设计成脱离系统 UI 模型的独立进程 `main()`。
- XML/JSON5、资源、签名、权限和打包配置不是公共 C++ 实现，不能从平台工程中省略。
- 不为追求相同的 `main()` 名称引入额外公共线程或阻塞鸿蒙 UI 线程；统一的是应用创建语义和其后实现，不是事件循环写法。

对 `estarxapp` 的实际核对结果：

- Android 在 `jni/src/main_jni.c:72` 以 `main_jni(ANativeActivity*)` 启动，并在 `:126` 调用 `estarx_start()`；但 `jni/AndroidManifest.xml:67` 声明自定义 Application，`:80` 声明 `MyStartActivity`。`MyStartActivity.java` 继承 jar 中的 `StartActivity`，反编译确认后者继承 `android.app.NativeActivity`，且包含 WebView、键盘、权限等平台逻辑。因此该工程 Android 也不是无 Java 平台壳。
- 鸿蒙在 `HmosProject/entry/src/main/module.json5:16` 将入口声明为 `EntryAbility.ets`；`EntryAbility.ets:44` 加载 ArkTS 页面，`Index.ets:346` 才调用 `EstarXNapi.mainOhos()`，`:819` 声明 XComponent。对应 C++ `main_ohos.cpp:188` 是 N-API 回调，`:237` 调用 `estarx_start()`。
- 所以 `estarxapp` 的共同点是 `estarx_start()` 之后的核心，入口仍然是 Android NativeActivity/JNI 与鸿蒙 ArkTS/N-API 两条不同引导链。本项目只采用“公共核心共享、系统壳保持最薄”的边界，不复制其厚平台壳和业务入口配置。

Android 构建基线已经确定：AGP 8.5.2、Kotlin 2.0.0、Gradle 8.9、JDK 17、NDK 26.1.10909125，C++17，minSdk 26，compileSdk/targetSdk 34，首个 ABI 为 arm64-v8a。Kotlin 2.2.10 与 AGP 8.5.2 lint 使用的 Kotlin 2.0 元数据不一致，因此统一使用 Kotlin 2.0.0，不通过忽略 lint 错误绕过。

鸿蒙构建基线已经确定：DevEco SDK 5.0.5/API 17、C++17、arm64-v8a、ArkTS + N-API。设备为 API 26 时兼容该构建目标，但安装签名与系统版本兼容是两件事。

仍需后续确认：

- 双端真实设备的有效调试签名、安装和行为验证。
- 第三端的最小 SDK、构建工具、包格式、ABI 和依赖策略。
- 第三平台及其设备矩阵。

### 2.4 文本和资源

首版只提供平台字体执行的单行、裁剪文本，支持字号、颜色、对齐和粗体。`AppConfig::measureText` 在 UI 线程同步注入平台测量：Android 使用 `Paint.measureText`，鸿蒙使用 `MeasureText.measureText`，结果统一为物理像素；未注入或测量失败时才使用确定性近似宽度。core 不负责换行、复杂整形、字体回退或富文本。

- 自定义字体、换行、多语言与字体缩放留待后续实现。
- 首个 Demo 不依赖网络图片或复杂资源。
- 不能把当前文本能力宣称为完整文本 UI。

### 2.5 多视图 C 页与单 Web D 页的内容类型

C 页使用 C++ 自绘 View、Android/鸿蒙系统 WebView 和确定性本地条目，不创建多个物理 Surface。进入 C 页时 Header 已收起，Tab 与正文从屏幕下方开始，首段上滑先把正文拉到 Tab 下方，再进入共享 Header 和页内滚动逻辑。行情页保持自绘，资讯页加载线上沪锡 2701 持仓排行，自选页使用本地 HTML。当前验证页内多 View 布局、共享状态、分页、纵向滚动、惯性、菜单以及多个系统 Web 组件的承载，不是系统多 Surface 合成能力。C 页菜单第一项继续 push 到 D 页；D 页在顶栏下全宽放置一个 Web 节点，加载同一线上排行，返回时销毁 D 的组件并恢复 C 的菜单现场。

- Scene 可通过 `svk::WebView` 创建一个或多个 Web 节点。平台宿主按 RouteId + ViewId 同步整帧快照，按 ViewTree 顺序合成。被裁剪的节点保留已创建的实例；仍留在导航栈中的 Route 继续以不可见描述出现，只隐藏并保留已创建实例；Route 出栈后节点才从帧快照消失并释放。转场期间可同时保留离场与入场 Route 的实例，高度回调携带 RouteId 防止串页。
- 帧描述的 `WebInputMode` 指定按下入口。C 页资讯使用 `Coordinated`，本地自选与菜单覆盖区域由 `Scene` 接管，D 页使用 `Native` 保留独立网页交互。平台按可见裁剪范围和绘制顺序命中，按下后固定目标。
- 双端从固定全屏宿主提交物理像素坐标和原始采样时间。Android 在 `dispatchTouchEvent` 分发前观察，外层接管时给 WebView 一次 `ACTION_CANCEL`。鸿蒙在联动区域使用 `HitTestMode.Transparent`，由全屏层采样，Web 的移动和裁剪不参与触点换算。采样时间在按下时与帧时钟对齐。
- `InputDispatcher` 在按下时中止旧惯性，`DragGesture` 首次达到 8 个逻辑像素时锁定主轴。点击留在网页。横向命中结果尚未返回时保持原方向，图表和横向滚动容器独占横滑，普通区域横滑由父级 `PagerView` 拦截，纵拖由 `ScrollView` 处理并调用 C 页的嵌套消费策略。上滑先收 Header 再滚正文，下滑按相反顺序消费同一段位移。仅页内偏移变化时直接更新 Web 滚动和绘制，跨边界保留余量。单次横拖最多切到相邻页，Tab 可直接跳页。
- `platform/web_input.h` 为两个平台提供同一份文档脚本。联动页使用 `touch-action: pan-x`，脚本上报按下时的 DOM 命中，在判定期间读取手势归属。Canvas 和 ECharts 在点击或横滑成立后才收到起点，纵拖时避免弹出提示或移动区间滑块。网页原生横向溢出容器、范围输入框及 `data-svk-horizontal` 标记区域也保留横滑。独立网页只安装内容尺寸观察器。
- 远程 URL 使用固定视口和 `ASYNC_RENDER`，本地整页平移文档在创建时使用 `SYNC_RENDER`，运行中不切换模式。鸿蒙滚动值由控制器直接消费，只有几何、内容、输入模式或可见性变化才替换 `@Observed` 状态，避免滚动帧触发 Web 组件更新。Web 由位于绝对裁剪区域的容器通过 `clip(true)` 裁剪，Web 自身使用相对容器的位置，联动期间不创建临时 `clipShape`。
- C/D 页共用 app 层 `AppTopBar`。D 页使用 `Column` 组合顶栏与正文，正文使用带 weight 的 `Row` 全宽布置线上 Web；C 页使用 core 的 `PagerView` 组合三个页面并预取一个相邻页，行情页使用 `ListView`，两个 Web 页使用固定视口的 `ScrollView`。容器统一管理分页几何、滚动边界、惯性、滚动条、动画帧和暂停；EntryReveal → Header → 页内滚动的顺序和单次横拖的 Web 手势归属仍是 C 页专属策略。抽屉由 Scene 持有的 `DrawerView` 统一实现，C 页只声明右侧位置、宽度、顶栏偏移、标题和菜单项；动画、遮罩、输入、关闭、返回和帧调度不进入页面代码。
- 可预先确定高度的本地文档通过 `setDocumentHeight()` 启用整页平移。远程 URL 使用系统 Web 的内部滚动，初始高度为 0；Android 在文档可绘制后读取 WebView 原生纵向滚动范围与视口长度之差，加上视口高度回报给 core。页面加载、视口尺寸和 DOM 滚动范围变化触发复测，实际滚动按当前原生范围夹取。鸿蒙使用当前 DOM 的可滚动距离与布局视口宽度之比换算物理像素，避免 Web 刚创建时 `getPageHeight()` 读到过期尺寸。加载后 500 ms 仍未收到 DOM 尺寸时才读取系统高度。core 根据真实物理像素高度限制滚动范围，高度缩小时同步夹取已有偏移。返回 Route 重建 Web 时，`ScrollView` 保留暂停前的目标偏移，按当前实际高度限制显示位置，直到用户再次纵拖。
- Android 用 `Choreographer` 的帧时间推进惯性。可见且尺寸不超过宿主的联动 URL WebView 启用 `offscreenPreRaster`，离开视口时关闭。仅 Web 偏移变动的帧复用主 Canvas，JNI 只同步可见 Web 的位置和内部滚动值，同帧更新 Overlay。Header、分页、菜单、视口或文档变化时恢复完整提交。
- 菜单和滚动条绘制在独立的透明 Overlay 上。鸿蒙帧调度使用 `displaySync`，动画期间保持回调，静止时停止，请求范围为 30–120 Hz、期望 120 Hz；页面 active 状态同时门控请求和渲染，隐藏后的 Web 高度回调不能重新启动帧调度。
- Route push/pop 使用 core 持有的 240ms 单时钟全宽滑动。逻辑目标在输入或帧边界立即确定，双 Scene 画面在终点完成生命周期；Canvas、Overlay 和 Web 几何共用 easeOutCubic 进度。转场通过独立的 `inputEnabled=false` 拦截页面输入，不改写 Web 的交互模式和已注入脚本；返回、前后台和异常时间戳通过同一完成路径落定。
- Push 到目标位置含可见 Web 节点的新 Route 时，转场先处于准备阶段：进度保持 0、输入继续被拦截，快照为入场 Route 输出目标布局的 `preload + transitionPreload` 描述而不绘制它。宿主创建隐藏实例并开始加载后调用 `webViewsPrepared(routeId)`；core 只有收到匹配入场 Route 的确认才在下一帧启动动画。准备阶段最多等待 300ms 后自动开始，避免宿主异常时导航永久停住。`PagerView` 通过 `offscreenPageLimit` 对相邻页只输出 `preload`，不触发 Route 确认；转场、离场和后台 Route 不新增页内预取，预取在目标页静止后执行。Pop 直接开始动画，复用栈内保留的 Route Web 实例。
- 本地 HTML 继续关闭 JavaScript；指定远程排行 URL 启用 JavaScript 和 DOM Storage（页面用 `localStorage` 缓存接口数据，Android WebView 与 ArkWeb 默认均不开启），双端声明 `INTERNET` 权限。鸿蒙 `loadData` 的 base/history 使用空占位，避免 HTML 中的 `#` 颜色值被当作 URL 片段。
- 其他平台组件、多物理 Surface 仍是后续独立探针范围。

## 3. 建议在首个 Scene 前完成的最小探针

这些探针属于新项目技术验证，不复制旧工程：

1. App 能创建窗口/根宿主并退出。
2. 自绘后端能清屏、绘制几何图元并正确处理尺寸变化。
3. 原始触摸能转换到统一坐标，包含 pointerId 和时间戳。
4. VSync 或等效机制能按需请求一帧，静止时不持续空转。
5. 系统返回、前后台和底层绘制目标重建能进入统一生命周期。
6. 如果 C 页需要系统组件，验证它与自绘内容的层级、裁剪和命中。

探针只证明平台可行，不替代 A/B/C 完整 Demo 验收。

## 4. 后续才决策

以下不阻塞第一条最小链路，不提前建设：

- 真实 HTTP/TCP 数据层及其线程方案。
- 复杂字体整形、完整图片解码和可访问性体系。
- 通用控件库、Table、复杂图表。
- SceneHost/平台成员池化容量。
- 局部布局、dirty rect、离屏缓存和复杂动画。
- 进程被杀后的页面状态持久化。
