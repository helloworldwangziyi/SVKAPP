# 点击导航与转场全流程：从 Button Up 到双 Scene 动画

## 1. 学习目标

读完本文，应能独立回答：

1. `navigateTo()` 为什么只登记导航意图？
2. 为什么按钮点击后通常不需要等下一帧，`activeScene()` 就已经变成新页面？
3. 逻辑 Route 切换与视觉转场完成有什么区别？
4. Push/Pop 期间新旧 Scene 如何存活、绘制和执行生命周期？
5. `requestFrame()`、`applyPending()` 和 `advanceTransition()` 分别负责什么？
6. 转场中输入、系统返回、前后台和连续导航如何落定？
7. Android、鸿蒙如何同步 Canvas、Overlay 和系统 Web？

本文以首页 A 点击“进入自绘详情”进入详情页 B 为例。

## 2. 一句话总览

```text
Button Up
  → onClick 登记导航意图
  → 输入回调退出后开始导航事务，立即确定逻辑 Route
  → 后续帧用同一时钟推进新旧 Scene 的全宽滑动
  → 到达终点后完成 onResume / onStop / 销毁并恢复输入
```

两条链路职责独立：

```text
导航链路：requestPush → pending → flushNavigation → applyPending → transition
绘制链路：requestFrame → 平台帧调度 → render → Canvas/Web 快照 → 系统合成
```

`requestFrame()` 只请求画面更新。`applyPending()` 确定逻辑导航结果并创建转场。`advanceTransition()` 只推进当前转场，不会重复执行上一次的 Push。

## 3. 参与对象与职责

| 对象 | 职责 |
| --- | --- |
| `InputDispatcher` | Down 时确定目标，把整段手势固定投递给同一 View |
| `Button` | 维护 pressed，在有效 Up 时调用一次 `onClick` |
| `Scene` | 拥有页面状态和 ViewTree，提交 Push/Pop 意图 |
| `Application` | 串联输入门控、导航边界、转场帧、平台生命周期 |
| `Navigator` | 唯一写入 Route 栈，拥有当前转场和被 Pop 的离场 Route |
| `TransitionSnapshot` | 一次转场的只读画面描述，包含双 Scene、RouteId、generation 和进度 |
| `CanvasRenderer` | 执行图元、Clip 和平移命令，不推进页面状态 |
| `WebComponentHost` | 按 RouteId + ViewId 保留系统 Web，并应用同一帧的几何 |

所有权关系：

```text
Application
  └─ Navigator
      ├─ Route 栈
      │   └─ Scene → ViewTree
      └─ Transition
          └─ removed：Pop 已逻辑出栈、仍等待退场完成的 Route
```

Push 的旧 Route 仍位于栈内。Pop 的旧 Route 在逻辑上立即出栈，但由 `Transition::removed` 持有到动画结束。

## 4. 从 Button Up 到 pending

首页按钮注册：

```cpp
detail->setOnClick([this] {
    navigateTo<DetailScene>(density_);
});
```

调用链：

```text
Scene.navigateTo()
  → SceneRuntime.pushScene()
  → Application.pushScene()
  → Navigator.requestPush()
```

`requestPush()` 保存新页面、设置意图并请求帧：

```cpp
pendingScene_ = std::move(scene);
pending_ = Pending::Push;
runtime_.requestFrame();
```

此时：

```text
routes_：仍只有 Home Route
pendingScene_：已经创建的 DetailScene
pending_：Push
current：HomeScene
```

`navigateBack()` 经过 `Application.popScene()` 和 `Navigator.requestPop()` 登记 `Pending::Pop`。pending 只有一个槽位，新意图覆盖旧意图，避免连续点击形成无界队列。

## 5. 输入边界立即开始导航事务

`Application::dispatchPointer()` 在输入分发后调用 `flushNavigation(event.timeSeconds)`：

```text
取消旧输入会话
  → Navigator.applyPending(timeSeconds)
  → 绑定逻辑目标 Scene 的输入根
```

见 `core/src/application.cpp` 的 `dispatchPointer()` 和 `flushNavigation()`。

因此普通按钮点击不需要等待 VSync 才改变 `activeScene()`：

```text
onClick 返回
  → dispatchPointer 尚未返回
  → applyPending 已把 Detail Route 放入逻辑栈
  → activeScene() == DetailScene
  → Detail 入场转场正在进行
```

`navigateTo()` 本身返回时仍未入栈；整个 `dispatchPointer()` 返回时，逻辑导航已经确定。

## 6. Push 的生命周期与转场状态

`Navigator::applyPending(timeSeconds)` 的 Push 开始顺序：

```text
HomeScene.onPause()
  → DetailScene.attachRuntime()
  → 分配 RouteId
  → DetailScene.onStart()
  → Detail Route 入栈
  → 创建 Push Transition，记录 startTime 和 transitionGeneration
```

此时：

```text
Route 栈：[Home Route, Detail Route]
current：DetailScene
转场 outgoing：HomeScene
转场 incoming：DetailScene
输入：由 Application 统一拦截
DetailScene.onResume()：尚未调用
```

`DetailScene.onResume()` 在转场完成或被迫落定后调用，与“恢复可交互”语义一致。HomeScene 保留在栈内，其计数等页面状态不会因入场动画丢失。

## 7. Pop 的生命周期与延迟销毁

Pop 开始顺序：

```text
DetailScene.onPause()
  → Detail Route 从逻辑 routes_ 出栈
  → Transition::removed 接管 Detail Route
  → HomeScene 成为 current
  → 创建 Pop Transition
```

转场期间 HomeScene 和 DetailScene 都有效，所以退场页面仍可绘制。此时不能提前销毁 DetailScene，也不能调用 HomeScene.onResume() 并恢复输入。

Pop 完成顺序：

```text
DetailScene.onStop()
  → 释放 removed，销毁 DetailScene 和 ViewTree
  → HomeScene.onResume()
  → 恢复页面输入
```

`Application::routeCount()` 在 Pop 开始时已经减少；它表示逻辑导航结果，不表示退场资源已经释放。

## 8. 单时钟转场如何推进

转场时长为 240ms。`Navigator::advanceTransition(timeSeconds)` 使用与输入、页内动画相同的宿主秒时钟：

```text
线性时间 t = clamp((timeSeconds - startTime) / 0.24, 0, 1)
视觉进度 progress = 1 - (1 - t)^3
```

所有画面读取同一个 `progress`，不分别启动动画。

Push：

```text
Home：x = -viewportWidth × progress
Detail：x = viewportWidth × (1 - progress)
```

Pop 使用相反位移。两页全宽首尾相接，避免系统 Web 与另一页主 Canvas 在重叠区域产生交叉层级。

到达终点后，`finishTransition()` 统一完成生命周期。非有限时间戳会立即落定转场，避免动画永久停留。

### 入场平台组件准备

Push 的目标 Route 在目标位置含可见平台组件时，转场先进入准备阶段，进度保持 0，离场页面保持原画面：

1. `flushNavigation()` 布局入场 Route，并检查其目标位置的平台组件描述。
2. `Application::render()` 为入场 Route 提交目标布局的 Web 描述，设置 `preload=true` 与 `transitionPreload=true`，此时不绘制入场 Canvas/Overlay。
3. 平台宿主创建透明节点、按来源开始加载，全部就绪后调用 `notifyPlatformPrepared(routeId)`。
4. 下一帧 `advanceTransition()` 才设置动画起点；最多等待 300ms 后自动开始，防止宿主未确认时导航卡死。

Pop 不等待准备，直接复用仍留在栈内的 Route Web 实例。Route 仍存在但已不在当前转场/当前页时，其 Web 节点以不可见描述保留在快照中，宿主不销毁已有实例。

## 9. render 如何生成双 Scene 帧

`Application::render()` 的主要顺序：

```text
提交帧前 pending
  → advanceTransition(timeSeconds)
  → 获取逻辑目标 Scene
  → 目标 Scene.onFrame(timeSeconds)
  → 提交 onFrame 中新产生的 pending
  → 重新获取 Scene 和 TransitionSnapshot
  → 布局新旧 Scene
  → 绘制主 Canvas、Overlay 并收集 Web 描述
  → transitioning || scene.needsFrame() 决定是否继续请求帧
```

转场只推进目标 Scene 的 `onFrame()`；离场 Scene 已 `onPause()`，保留当前画面状态。

普通帧只绘制 current。转场帧按层级绘制两页：

- Push：先旧页，后新页。
- Pop：先目标页，后退场页。

转场期间及转场结束后的第一帧强制完整生成主 Canvas，不能复用 Web 滚动优化前的命令缓冲区。

## 10. Canvas、Overlay 与 Web 使用同一进度

View 的布局和命中坐标不随视觉动画改写。Canvas 使用成对命令：

```text
PushTranslation
  → 一页的绘制命令
PopTranslation
```

Android 在系统 Canvas 上执行 `save/translate/restore`，鸿蒙在 `CanvasRenderingContext2D` 上执行相同作用域操作。

Overlay 使用相同平移。每个 Web 描述也会：

1. 写入所属 `routeId`。
2. 平移 `bounds` 和 `clipBounds`。
3. 与宿主视口重新求交。
4. 在转场期间设置 `inputEnabled=false`，由 core 输入门控统一拦截，同时保持 `inputMode` 不变。

平台使用 `RouteId + ViewId` 作为系统 Web 实例键。这样新旧 Route 即使包含相同 ViewId，也不会复用错实例。文档高度回调同时携带 RouteId；Pop 完成的 Route 已不存在，后续回调会被 core 拒绝。

`preload=true` 表示宿主应创建并加载隐藏节点，既可用于 Pager 页内预取，也可用于 Route 转场准备；只有 `transitionPreload=true` 会触发转场确认。节点可见后清除 `preload`，保留 Route 的隐藏描述不设置 preload，只用于让宿主保留已有实例。

## 11. 输入、中断与连续导航

### 转场中触摸

`dispatchPointer()` 和 `dispatchWebPointer()` 先按事件时间推进转场：

- 已自然结束：完成生命周期后正常分发本次事件。
- 仍在进行：取消当前输入会话并拦截页面输入，不点击任何移动中的按钮。

### 转场中系统返回

`handleBack()` 先调用 `finishTransition()` 落定当前转场，再按正常优先级处理目标 Scene 的返回状态和 Route Pop。

因此“进入中返回”会先完成入场，再开始一次明确的 Pop，不叠加第二个时钟。

### 前后台

`Application::onPause()` 先落定转场，再暂停当前 Scene。Pop 页面会按同一路径停止和销毁，不因后台停留而泄漏。

### 转场中产生新导航意图

`applyPending()` 发现旧转场仍在运行时，先完成旧转场，再从 pending 槽位取出最新意图。任何时刻仍只有一个导航结果写入者和一个活跃转场。

## 12. Android 与鸿蒙帧链路

Android：

```text
Navigator.requestPush/requestPop
  → Application.requestFrame
  → JNI
  → SceneHostLayout.requestFrame
  → Choreographer.postFrameCallback
  → nativePrepareFrame(timeSeconds)
  → Application.render
  → sceneView / Web / Overlay 同步
  → 系统 onDraw 执行已保存的 Canvas 命令
```

鸿蒙：

```text
Application.requestFrame
  → N-API FrameHost.requestFrame
  → displaySync.start
  → RuntimeHost.render(timeSeconds)
  → Application.render
  → Canvas / WebComponentHost / Overlay 同步
```

只要 `Navigator::transitioning()` 为 true，`render()` 就继续请求帧；转场结束且页面没有页内动画或惯性时，双端停止连续调度。

## 13. 为什么仍保留 render 中的 flushNavigation

导航来源不只有 Button：

- `Scene::onFrame()` 在动画结束后请求导航。
- 已投递到 UI 线程的数据结果触发导航。
- 其他公共 C++ 逻辑直接调用 `pushScene()` / `popScene()`。

这些路径不经过 `dispatchPointer()`，只能依靠下一次 `render()` 提交。`onFrame()` 后再次 flush，可以避免继续使用旧 Scene 的 root 布局和绘制。

## 14. Host 验证与设备验证

Host 测试不设置平台 `requestFrame` 回调，手动调用 `render()` 提供确定时间：

- 输入边界后逻辑 Route 已改变。
- 中间帧包含两页及预期平移。
- 转场中点击不会改变 Route。
- 进入中返回、前后台和非有限时间均能落定。
- Pop 完成前旧 Route 可查找，完成后才 `onStop` 和销毁。
- 不同 Web Route 在转场中同时存在，身份与高度回调互不串页。
- 新 Route 的目标可见 Web 节点先以 `preload + transitionPreload` 描述出现；宿主确认前动画不推进，超时后兜底；Pager 页内预取只使用 `preload`，不确认 Route；被覆盖 Route 的 Web 描述在离场后以不可见形式继续存在。

见 `tests/test_application.cpp` 的转场与 Web Route identity 用例。

Host 测试证明核心状态机；Android/鸿蒙构建证明桥接可编译。真实系统合成、移动中的 Web 层级、输入拦截和前后台仍需设备验证。

## 15. 常见理解偏差

### “activeScene 已改变，所以转场已经完成”

`activeScene()` 在输入边界反映逻辑目标。`transitioning()` 和 `transitionProgress()` 才表示视觉事务是否仍在进行。

### “requestFrame 会执行 applyPending”

`requestFrame()` 只安排平台帧。`applyPending()` 由输入或帧边界的 `flushNavigation()` 调用。

### “下一帧会再次 Push 同一个 Scene”

pending 在第一次提交时已经取出并清除。后续帧只调用 `advanceTransition()` 推进已有事务。

### “Pop 开始就应该销毁旧 Scene”

逻辑 Route 在 Pop 开始时出栈，但旧 Scene 由 Transition 保留到退场结束，之后才能停止和销毁。

### “Canvas 平移会改变 Button.frame”

平移是独立的绘制命令。View 布局与命中保持逻辑坐标，转场期间输入由 Application 统一拦截。

### “Web 只用 ViewId 就能保持身份”

转场会同时存在两个 Route，必须使用 `RouteId + ViewId`，高度回调也必须携带 RouteId。

## 16. 推荐阅读顺序

1. `app/src/home_scene.cpp`：按钮如何调用 `navigateTo()`。
2. `core/include/svk/scene.h`：Route、TransitionSnapshot 和 Navigator 契约。
3. `core/src/scene.cpp`：pending、双 Scene 所有权和生命周期。
4. `core/src/application.cpp`：输入门控、转场帧和双 Scene 绘制。
5. `core/src/canvas.cpp`：平移命令。
6. `platform/android/app/src/main/cpp/android_bridge.cpp`：Android 帧和 Web 桥接。
7. `platform/harmony/entry/src/main/cpp/native_entry.cpp`：鸿蒙帧和 Web 桥接。
8. `tests/test_application.cpp`：确定时间下的转场回归。

## 17. 最小记忆卡片

```text
navigateTo / navigateBack：登记意图。
applyPending：确定逻辑 Route 并开始唯一转场。
activeScene：逻辑目标，不代表动画完成。
Transition：保留双 Scene 和 Pop 所有权。
advanceTransition：用宿主时钟生成唯一进度。
render：同帧绘制 Canvas、Overlay 和 Web 几何。
finishTransition：统一完成 onResume / onStop / 销毁。
输入边界：可立即切换逻辑 Route。
转场期间：统一拦截页面输入。
Web 身份：RouteId + ViewId。
```
