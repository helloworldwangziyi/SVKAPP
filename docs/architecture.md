# SVKApp 总体架构

## 1. 核心结论

SVKApp 从应用语义出发，采用以下结构：

```text
Application
  → Scene：一个完整逻辑界面
    → ViewTree：页内布局、绘制、输入与联动
      → Canvas / PlatformComponent：绘制与平台能力描述
        → RenderBackend / SceneHost：具体平台实现
```

三个基本粒度必须分离：

| 粒度 | 主要职责 | 是否是最小导航单位 |
| --- | --- | --- |
| Scene / Route | 完整界面、页面状态、页面生命周期和导航关系 | 是 |
| ViewNode | 页内布局、绘制、命中、交互和 dirty | 否 |
| RenderTarget / PlatformComponent | 实际渲染和系统合成资源 | 否 |

Surface 不再决定公共页面结构。一个 Scene 可以只有一个自绘绘制目标，也可以按内容需要组合多个系统组件；这两种情况不改变导航语义。

## 2. 分层与依赖方向

```text
apps/<app>/
  页面、View 组合、业务状态、语义事件、导航意图
                         │
                         ▼
core/
  Application / Navigator / Scene / Overlay
  ViewTree / Layout / Paint / Input / Gesture
  Dirty / FrameScheduler / 平台组件描述
                         │
             一致的 frameId + revision
                         │
                         ▼
platform/<os>/
  AppHost / SceneHost / 输入适配 / 生命周期 / 系统组件 / 转场
                         │
                         ▼
renderer/<backend>/
  Canvas 绘制命令执行、渲染目标、尺寸变化和资源重建
```

依赖原则：

- App 页面只依赖 core，不直接持有系统 View、窗口或 GPU 对象。
- core 同时不依赖 Android、鸿蒙或第三平台的界面 API。
- 平台宿主不包含具体 App 页面、固定页面数量和业务导航规则。
- renderer 执行 core 产生的绘制内容，不反向拥有页面状态。
- 系统组件通过类型明确的能力描述和适配协议接入，不使用通用字符串命令通道。

目录结构是目标依赖方向，不代表当前已经创建这些源码模块。

### 2.1 统一应用入口与平台引导入口

公共应用入口只有一份 C++：

```text
app/create_application.cpp
  createApplication()
    → Application
    → 初始 Scene / Navigator / 页面装配
```

各平台原生引导只负责适配并调用该入口：

```text
Android Kotlin Activity → JNI ──┐
                                ├→ 同一个 C++ createApplication()
鸿蒙 ArkTS → C++ N-API 适配 ─────┘
```

- `createApplication()` 及之后的页面创建和导航逻辑不允许按平台分叉。
- 平台引导入口不做阻塞式公共 `main()` 假设；Android 与鸿蒙按各自事件循环驱动同一个 Application。
- Android 使用 Kotlin `android.app.Activity`、SurfaceView/ViewGroup 和 JNI，负责系统对象、真实视图父子关系、输入、生命周期与平台能力；鸿蒙使用 ArkTS 创建 Ability、加载 XComponent 并转发生命周期。两端平台代码都不能创建公共页面或决定导航结果。
- XML/JSON5、资源、签名和打包配置属于平台工程，不属于公共 C++ 应用实现。
- 平台系统组件需要 Java/ArkTS API 时，只能在平台适配层增加桥接，不能形成第二套应用入口或业务实现。

## 3. Application、Scene、Route 与 SceneHost

### 3.1 Application

Application 是 App 级运行边界，负责：

- 创建 Navigator、帧调度和必要共享服务。
- 接收平台宿主生命周期。
- 建立初始 Route。
- 统一处理系统返回和 App 最终关闭。
- 保证平台回调进入正确的 UI 执行上下文。

不通过全局 App 指针让任意 View 反向访问所有服务。

### 3.2 Scene

Scene 是一个完整逻辑界面，拥有：

- 自己的 ViewTree 根。
- 页面语义状态。
- 页面级输入与 Overlay 关系。
- 页面生命周期。
- 数据订阅的拥有关系。
- 向 Navigator 提交导航意图的能力。

Scene 不直接执行平台 push/pop，不直接创建 Surface，也不在绘制回调里修改业务状态。

### 3.3 Route

Route 是导航栈中的一个条目，记录：

- 稳定 `RouteId`。
- Scene 类型与导航参数。
- 当前导航事务和 `transitionGeneration`。
- 导航先后关系与保留策略。

第一版一个活跃 Route 对应一个 Scene，但二者身份仍不混用。Route 的导航父子不能写入 ViewNode 的布局父节点。

### 3.4 SceneHost

SceneHost 是平台侧物理宿主，负责：

- 根容器和绘制目标。
- Scene 所需系统组件的创建、绑定与销毁。
- 将统一布局结果应用到平台成员。
- 将系统输入、前后台、尺寸变化和系统返回传给 core。
- 执行平台承担的整页转场。

SceneHost 不决定导航结果，不拥有业务数据，也不复制一套页面 ViewTree。

## 4. 最小持久 ViewTree

### 4.1 节点职责

ViewTree 是一棵保留节点树，不是 Flutter 三棵树，也不是平台系统视图树。每个 ViewNode 只承载实际需要的公共职责：

- `ViewId` 和实例 generation。
- 唯一布局父节点和有序兄弟节点。
- 布局属性、约束、尺寸与 `bounds`。
- `clip`、`visible`、`interactive`。
- Native 绘制属性或类型明确的平台组件配置。
- 输入处理和语义事件注册。
- dirty 状态。

导航父子、业务数据所有权和平台资源所有权不属于 ViewNode 的布局父子关系。

通用组合能力由 `Column`、`Row` 和 `Stack` 提供；`Row` 与 `Column` 分别在水平、垂直方向支持 margin、spacing 和 weight 分配。App 共享的 `AppTopBar` 位于 app 控件层，不进入 core 的业务无关接口。

`ViewGroup` 支持在指定位置插入、移除和重排直接子节点。Application 在当前输入根上监听结构变化，先取消目标输入会话，再允许树修改；移除的 Web 节点从下一帧快照消失，由平台销毁实例。`ListView` 将同一组操作转发给内部条目容器。

`TextView` 通过 `AppConfig::measureText` 使用平台实际单行文本宽度，测量器沿 ViewTree 传递并覆盖后续插入的节点。平台只提供同步测量，不在布局阶段启动异步任务。

`ScrollView` 是通用纵向滚动容器，支持自绘内容平移与平台组件固定视口两种模式，并统一处理滚动边界、手势、惯性、滚动条和暂停后的偏移恢复。`ListView` 通过内部 `Column` 组合保留条目，首版不做条目回收或虚拟化。`PagerView` 统一处理分页几何、可见页绘制、横向手势和选页动画；底层 `ScrollModel`、`FlingModel`、`PagerModel` 仍只保存平台无关状态，不拥有平台组件。

`InputDispatcher` 在 Move 时按祖先顺序询问手势拦截：纵向滚动由 `ScrollView` 接管，横向分页由 `PagerView` 接管；切换目标时先取消原子节点手势，再补发本次 Down，保证按钮点击与拖动不会同时生效。Down 不在父容器中重新指定目标，未形成拖动的 Up 始终返回原 Button。Scene 统一递归推进 ViewTree 的动画、帧需求和暂停，不需要页面逐项驱动容器。

平台组件的隐藏准备与可见激活分离。`PagerView::setOffscreenPageLimit()` 默认值为 0，页面可声明选中页两侧的有界预取范围；范围内被裁剪的 Web 以 `preload` 描述提前创建和加载，但不显示、不接收输入。`transitionPreload` 独立标记 Route 转场需要等待的准备，页内预取不得推进导航状态机。转场、离场和后台 Route 不新增页内预取，预取在目标页静止后执行；Route 出栈仍按现有快照生命周期释放实例。

C 页继续拥有 EntryReveal、Header 与页内滚动的消费顺序及 Web 手势策略，避免把产品规则固化到通用容器。`DrawerView` 是 Scene 持有的通用 Overlay。App 只声明左右位置、宽度、顶部偏移、标题和菜单项；core 统一处理抽屉动画、遮罩、真实按钮命中、点击遮罩关闭、系统返回、输入优先级和帧需求。页面覆盖滚动区域或顶栏偏移属于界面配置，不在页面中重复实现抽屉手势。

### 4.2 自绘与平台组件

普通 Container、Button、图形、文本和列表项默认是自绘 View：

- 共享 Scene 所需的一个或少数绘制目标。
- 不为每个 View 创建 Android View、ArkUI 组件或独立 Surface。
- Button 等控件由布局、交互状态、命中、语义回调和纯绘制共同组成。

只有确实需要系统能力的节点才成为 PlatformComponent，例如 Web。平台组件具有：

- 稳定的 View 身份与独立的平台实例身份。
- 类型明确的配置和事件协议。
- 明确创建、隐藏、恢复、销毁与回调失效规则。
- 与自绘内容一致的几何、可见性和交互状态。

平台已消费的原始输入不再由 core 对同一区域重复合成分发。

### 4.3 控件与业务状态

控件只拥有 pressed 等内部交互状态；选中项、业务数据和页面结果由 Scene 或数据控制器拥有。

- 同一语义状态不得由控件与业务同时写入。
- 控件通过 `onClick`、`onSelectionChanged` 等类型明确的语义回调通知业务。
- 绘制只根据当前属性、内部状态和不可变数据快照生成内容。
- 绘制中不处理输入、请求数据、导航或直接调用平台资源。

## 5. 布局与多 View 组合

### 5.1 最小布局模型

采用“约束向下、尺寸向上、父节点决定位置”的基本模型，但只实现 Demo 所需能力：

- Container、Stack。
- 必要的 Row/Column、Padding 和尺寸约束。
- 根安全内容视口与窗口尺寸。
- 轴对齐 bounds 和 clip。

坐标统一使用物理像素、左上角原点；平台负责 dp/vp 等单位转换。安全区只在根宿主转换一次，不能各 View 或系统成员重复叠加。

### 5.2 一份几何，三种用途

同一次布局结果必须同时用于：

1. 自绘 View 的 Canvas 内容。
2. ViewTree 的命中区域与裁剪。
3. 平台组件和必要系统成员的几何更新。

不允许 core、平台宿主和输入系统分别计算互相不一致的位置。

### 5.3 页内布局与系统资源布局分离

- ViewTree 决定页面区域及其层级。
- 自绘 View 在该区域内生成绘制内容。
- PlatformComponent 在该区域内创建和布置真实系统对象。
- Web 文档内部布局仍由 Web 引擎负责，不由 ViewTree 代管。
- 需要位于系统组件上方的自绘 Overlay 由 Scene 在同帧单独生成。平台按“主 Canvas → 系统组件 → 透明 Overlay”的顺序合成，Overlay 不接收第二份原始输入；菜单等覆盖效果不通过隐藏 Web 实现。

普通分屏、覆盖和联动都由 Scene 的 View 组合表达，不为某个理想界面设置框架级特殊页面类型。

## 6. 输入分发与手势归属

### 6.1 输入链路

```text
系统原始输入
  → 平台输入适配：坐标、pointerId、动作、时间戳
  → 当前最上层 Overlay / Route
  → ViewTree 命中测试
  → InputSession 固定目标
  → 点击/拖动/滚动手势判决
  → View 语义回调
  → Scene 状态更新或导航意图
```

绘制目标和平台组件可以接收系统原始事件，但它们不承担 core ViewTree 的命中与业务事件所有权。

### 6.2 命中与捕获

- 从最上层 Overlay、当前 Route 和有序兄弟节点向下命中。
- 命中必须检查 bounds、祖先 clip、visible 和 interactive。
- Down 后建立 `InputSession`，至少记录 pointerId、目标 ViewId 和 gestureGeneration。
- Move/Up/Cancel 固定投递给本次会话所有者，不因轻微移出而换投。
- Up 只在会话有效并满足点击条件时触发一次目标 onClick。
- 第一版点击只通知目标 View，不实现无约束 DOM 式冒泡。

### 6.3 手势竞争与取消

- 点击、拖动、滚动和分页竞争时只有一个最终所有者。
- 方向锁定后，不在同一段手势中同时驱动横向分页和纵向滚动。
- 手势交接只发生在明确边界，不同时保留两个滚动写入者。
- View 删除/隐藏、Route 切换、Overlay 打开、系统 Cancel、多指冲突和绘制目标重建必须按规则取消会话。
- 平台组件或复杂组合子树已消费的输入，不再生成第二次 core 点击。

首版只实现 Demo 需要的竞争规则，不提前建设无限制的全局手势框架。

## 7. 多 View 联动

联动是 ViewTree、共享状态和统一帧调度的组合结果，而不是某个固定 Layout 类的专属能力。

- Scene 或明确控制器拥有语义状态。
- 相关 View 读取同一份状态快照。
- 一个滚动偏移只有一个写入者。
- 惯性、分页、抽屉等动画各自具有唯一执行者。
- 同一次关联动画共享时钟、进度和 easing。
- 平台负责底层联动时，core 不再保存第二份可写进度。
- 同帧涉及的自绘和平台成员使用同一 frameId/revision。

如果某个平台组合子树接管内部原始输入，它必须同时明确内部手势、滚动和生命周期边界；外层不能重复驱动。

## 8. Dirty 与一帧提交

### 8.1 Dirty 类型

第一版至少区分：

| 类型 | 触发示例 | 下一帧工作 |
| --- | --- | --- |
| LayoutDirty | 结构、尺寸、约束、窗口变化 | 重排相关子树及必要祖先/兄弟 |
| PaintDirty | 颜色、数据、pressed、主题变化 | 重新生成相关自绘内容 |
| PlatformDirty | 平台组件配置、几何、显隐变化 | 更新系统成员，不默认重建 |

同一帧的多次修改合并。无 dirty、无动画、无待处理事件时不请求无意义的新帧。

### 8.2 帧顺序

```text
输入 / 生命周期 / 数据结果
  → 在明确 UI 上下文更新状态并标记 dirty
  → 合并请求下一帧
  → 应用树结构变化
  → 布局并计算绝对 bounds / clip
  → 生成 Canvas 内容和平台几何
  → 以同一 frameId + revision 提交
  → 更新平台成员并执行渲染
```

首版可以重绘受影响的整个自绘目标；局部布局、dirty rect 和复杂缓存等待性能测量。

## 9. Navigator、Overlay 与转场

### 9.1 导航事务

Navigator 是导航结果的唯一写入者，至少提供 push、pop、replace 的明确语义。当前 push/pop/replace 转场按以下顺序执行：

1. 校验目标、参数、当前状态和重复操作。
2. 分配 RouteId 和 transitionGeneration。
3. 决定离场、入场 Scene，立即确定逻辑目标 Route。
4. 暂停离场 Scene，开始入场 Scene，并由 Transition 保留双 Scene 画面所需的所有权。
5. 用同一个宿主时钟推进转场，在首帧前为目标 Scene 建立有效布局。
6. 转场期间统一拦截页面输入，被覆盖 Scene 保留语义状态。
7. 到达终点或被迫跳过后，恢复目标 Scene 交互；被移除 Scene 先停止并失效回调，再安全释放资源。

快速重复点击只能被拒绝、合并或形成一个有界待处理意图，不能无限压栈。

### 9.2 Overlay 与返回

系统返回按可见层级处理：

```text
模态 Overlay
  → 当前 Scene 自己公开的可返回状态
  → App Route pop
  → 系统默认行为
```

被遮挡 Route 不响应输入和返回。Overlay 的遮罩、层级、输入门控和资源所有权独立管理，不伪装成普通布局子节点。

`InputDispatcher` 在新 Down 时先命中 Scene 的 Overlay，未命中再进入根 ViewTree，已建立的会话不重新命中。Application/Navigator 通过 `pause()`、`advanceFrame()`、`renderOverlay()` 和 `needsAnyFrame()` 统一串起页面与 Overlay 生命周期；App 不需要在页面回调中追加抽屉处理。系统返回先关闭可见抽屉，再处理页面返回状态和 Route pop。

### 9.3 转场路径

- 当前 push/pop/replace 使用 core 持有的 240ms 单时钟转场，逻辑 Route 在开始时确定，视觉生命周期在终点落定；replace 保持栈深度不变，并为新 Scene 分配新 RouteId。
- 纯自绘 Scene 复用同一根绘制目标，core 对两个 Scene 根生成成对的平移命令。
- 含系统组件的 Scene 也由 core 提供唯一进度；平台只执行 Canvas 平移并同步对应 Route 的 Web 几何，不启动第二个平台动画。
- 两页使用全宽首尾相接的位移，避免单一主 Canvas 与系统 Web 层在重叠区域产生交叉层级。
- 转场时新旧 Scene 均保持有效，Application 统一拦截页面输入，只有目标 Scene 执行帧回调。
- Web 实例和异步高度回调使用 RouteId + ViewId 区分；Pop/Replace 的 Route 完成销毁后拒绝迟到回调。
- 系统返回、前后台或异常时间戳跳过动画时，也必须通过同一完成路径落定导航并释放该释放的资源。
- 后续若改用平台 SceneHost 根容器转场，同一次转场仍只能选择一个执行源，不得同时移动 Scene 根和 SceneHost 根。
- Push 到目标位置含可见平台组件的新 Route 时，转场先进入准备阶段：进度保持 0，离场画面不变，只为入场 Route 提交目标布局的 `preload + transitionPreload` 平台组件描述。宿主创建并隐藏实例、开始加载后调用统一确认入口；core 收到确认后在下一帧启动动画，最长等待 300ms 作为兜底。准备期间页面输入继续被统一拦截。
- Route 仍在导航栈中时，其平台组件描述继续出现在每帧快照中并保持不可见，宿主隐藏而不销毁已创建的实例；Pop 返回该 Route 时直接恢复几何和输入，无需重新创建或加载。

## 10. 生命周期、身份与异步失效

### 10.1 生命周期原则

暂时隐藏与永久关闭分离：

- 隐藏：取消或落定输入/动画，停止可见绘制，保存必要语义状态。
- 恢复：同步最新窗口、环境和数据 revision，生成完整一帧后再恢复输入。
- 关闭：先失效关系、输入、订阅和回调，再释放平台及 GPU 资源。
- 关闭是终态；重新进入通过新实例或明确的新绑定完成。

系统底层绘制目标被销毁不等于 Scene 逻辑状态必须丢失；恢复时按当前状态重新布局和绘制。

平台组件实例跟随 Route 生命周期：被覆盖的 Route 隐藏实例但保留逻辑状态和已加载内容，Route 出栈后才释放。

### 10.2 身份

首版至少区分：

| 身份 | 用途 |
| --- | --- |
| RouteId / transitionGeneration | 导航栈条目与一次导航事务 |
| SceneId / generation | 一个逻辑页面实例及其有效代次 |
| ViewId / viewGeneration | 稳定布局/输入节点及其实例 |
| OverlayId / generation | 浮层及打开、关闭过程 |
| HostBindingId / generation | Scene 与平台宿主的一次绑定 |
| RenderTargetId / generation | 实际绘制目标及其重建 |
| PlatformComponentId / session | 系统成员及其异步会话 |
| pointerId / gestureGeneration | 一段输入及其归属 |
| frameId / revision | 一次一致的状态、布局、绘制和平台更新 |

异步回调先校验所有者与 generation，再决定是否接收。迟到事件只记录并丢弃，不捕获已销毁对象的裸指针。

## 11. 状态、线程与数据边界

- App、Scene、ViewTree、Navigator 和平台成员默认在明确的 UI 线程顺序调用。
- 网络、系统组件和其他异步回调通过显式投递进入该线程。
- 跨线程只传递有所有权的不可变结果或快照，队列必须有界。
- View 不拥有 socket、传输线程或平台控制器。
- 数据变化只更新状态并标记 dirty，不直接绘制。
- Scene 退出时注销其订阅；共享数据是否保留由数据层独立决定。
- 首版不引入独立 UI/Raster 多线程，也不通过全局锁隐藏所有权问题。

## 12. 资源复用策略

第一版首先保证**不缓存也能正确运行**：

- 纯自绘 Scene 之间复用长期根绘制目标，是渲染路径优化，不是页面状态缓存。
- 当前平台 Web 实例由 Route 持有，隐藏期间保留直至 Route 出栈；这不缓存已销毁 Route，也不复制业务状态。
- 含平台组件的 SceneHost 只有在退出转场、解绑、停止输入并使旧回调失效后，才可考虑复用。
- 正在显示、转场、持有输入或承担返回现场的资源不得被换绑。
- 复用只针对物理资源，不复制业务状态，不保存无界页面历史。
- 是否引入缓存及容量必须由设备资源测量和完整 Demo 数据决定。

## 13. 三端适配策略

公共部分：

- Scene、Route、ViewTree。
- 布局、命中、输入会话和手势规则。
- 导航事务与 Overlay。
- 状态、dirty 和帧协议。
- 绘制内容描述。

平台部分：

- App/窗口/根宿主。
- 输入、系统返回、前后台和安全区。
- 渲染后端和系统资源重建。
- 必须使用的系统组件。
- 平台承担的整页转场。

跨平台不是抹平所有系统差异，更不是以最低能力伪造一致。平台无法支持的组合必须明确返回不支持或采用经过评审的降级。

如果第三平台包含 iOS，渲染与窗口后端需要独立设计，不能将 Android/鸿蒙的 Vulkan 路径直接视为已跨三端。

## 14. 日志与验证契约

日志需能回答“哪个 Route、Scene、View、输入会话、平台成员和帧，为何接受、拒绝或失败”。建议字段：

```text
route_id, scene_id, view_id, overlay_id,
transition_generation, host_binding_generation,
render_target_generation, pointer_id, gesture_generation,
frame_id, revision, lifecycle_state, result, reason
```

- Info 只记录低频重要状态转换。
- MOVE、逐帧动画等高频信息使用 Debug/Verbose，并去重、限流或采样。
- Warning/Error 必须包含原因与后续处理。
- 不记录隐私数据、认证信息或无界负载。

host 自动测试证明核心逻辑；平台构建证明可打包；设备测试证明真实绘制、命中、滚动、转场和生命周期。三者不能互相替代。

## 15. 明确不采用的设计

- 从旧 Surface/LinkedLayout API 反向扩展出 App 框架。
- 把导航父子当成 View 的布局父子。
- 每个自绘 View 对应一个系统 View 或 Surface。
- 在绘制接口里接收输入、执行业务回调或直接导航。
- 全局 EventBus 广播所有点击、数据、平台和生命周期事件。
- core 与平台同时写同一滚动偏移或动画进度。
- 为所有 Route 无边界缓存系统资源。
- 用通用字符串命令和可空字段组合掩盖类型与所有权。
- 在首个 Demo 前一次性建设完整 Widget 体系或通用渲染框架。
