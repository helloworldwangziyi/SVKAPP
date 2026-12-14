# 点击导航全流程：从 Button Up 到新 Scene 绘制

## 1. 学习目标

读完本文，应能独立回答：

1. 点击自绘 Button 后，`onClick` 是如何被调用的？
2. `navigateTo()` 为什么只登记导航意图，没有立即修改 Route 栈？
3. `runtime_.requestFrame()` 和 `Navigator::applyPending()` 分别负责什么？
4. 为什么按钮点击后通常不需要等下一帧，`activeScene()` 就已经变成新页面？
5. Android 的 `Choreographer`、JNI 和 `Application::render()` 如何接上新页面绘制？
6. 为什么 `dispatchPointer()` 和 `render()` 都要调用 `flushNavigation()`？

本文以首页 A 点击“进入自绘详情”进入详情页 B 为例。

## 2. 一句话总览

```text
Button Up
  → onClick 提交导航意图
  → 输入回调退出后统一提交 Route 变化
  → requestFrame 请求平台安排绘制
  → 下一帧布局并绘制新 Scene
```

这里有两条相互协作、职责独立的链路：

```text
导航链路：requestPush → pending → flushNavigation → applyPending
绘制链路：requestFrame → 平台帧调度 → render → Canvas 命令 → 系统 onDraw
```

`requestFrame()` 只请求画面更新，不负责执行导航。`applyPending()` 只提交导航，不负责把新页面画到屏幕上。

## 3. 参与对象与职责

| 对象 | 职责 |
| --- | --- |
| `InputDispatcher` | 在 Down 时确定目标，把 Move/Up/Cancel 固定投递给同一 View |
| `Button` | 维护 pressed，在有效 Up 时调用一次 `onClick` |
| `Scene` | 拥有页面状态和 ViewTree，通过 `navigateTo()` / `navigateBack()` 提交导航意图 |
| `SceneRuntime` | Scene 面向 Application 的接口，提供请求帧、push、pop |
| `Application` | 串联输入、导航提交、帧生成和平台生命周期 |
| `Navigator` | 唯一拥有 Route 栈，保存 pending 意图并执行 Scene 生命周期 |
| `Route` | 导航栈条目，持有 RouteId 和一个 Scene |
| `AndroidHost` | 持有 Application，并把 core 的帧请求通过 JNI 转给 Kotlin |
| `SceneHostLayout` | 使用 Choreographer 合并和调度 Android 帧 |
| `CanvasRenderer` | 在系统 onDraw 中执行 core 已生成的绘制命令 |

关键所有权关系：

```text
Application
  └─ Navigator
      └─ Route 栈
          └─ Scene
              └─ ViewTree
                  └─ Button
```

当前 Button、ViewTree 和 Scene 具有共同的生命周期。导航销毁 Scene 时，也会销毁其中的 Button。

## 4. 前置过程：Button 为什么能收到 Up

### 4.1 Down 时确定唯一目标

Android 原始触摸经过 JNI 转为 `PointerEvent`，进入：

```text
Application.dispatchPointer()
  → InputDispatcher.dispatch()
  → 当前 Scene.root.hitTest()
  → Button.onPointerEvent(Down)
```

Down 命中后，`InputDispatcher` 保存目标 Button 和 pointerId。后续 Move/Up 不再重新命中，避免页面内容轻微移动后把手势投给另一个 View。

相关代码：

- `core/src/input.cpp:31`
- `core/src/view.cpp:134`
- `core/src/view.cpp:333`

### 4.2 Up 时先结束输入会话，再执行 onClick

有效 Up 的处理顺序是：

```text
InputDispatcher 清除 target_ / pointerId_
  → Button.onPointerEvent(Up)
  → 清除 pressed
  → 满足点击条件时调用 onClick
```

先清除输入目标，再执行业务回调，可以避免回调请求导航时，分发器仍把旧 Button 视为活动所有者。

## 5. onClick 如何变成导航意图

首页按钮注册：

```cpp
detail->setOnClick([this] {
    navigateTo<DetailScene>(density_);
});
```

`navigateTo()` 展开后相当于：

```cpp
runtime()->pushScene(
    std::make_unique<DetailScene>(density_)
);
```

调用链：

```text
Scene.navigateTo()
  → SceneRuntime.pushScene()
  → Application.pushScene()
  → Navigator.requestPush()
```

`SceneRuntime` 是接口，`Application` 是它的具体实现。Scene 因而不需要了解 Navigator、JNI 或 Android 宿主。

`Navigator::requestPush()` 做三件事：

```cpp
pendingScene_ = std::move(scene);
pending_ = Pending::Push;
runtime_.requestFrame();
```

见 `core/src/scene.cpp:32`。

此时状态为：

```text
routes_：仍然是原来的 Route 栈，HomeScene 仍是 current
pendingScene_：持有已经创建的 DetailScene
pending_：Push
```

`pendingScene_` 表示“已经提出、等待提交的导航”；它还不是可见页面，也不会接收输入。

## 6. requestFrame 到底做了什么

### 6.1 从 Navigator 到 Application

Application 构造 Navigator 时传入自己：

```cpp
navigator_(*this)
```

所以 Navigator 中的：

```cpp
runtime_.requestFrame();
```

会通过虚函数进入：

```cpp
void Application::requestFrame() {
    if (config_.requestFrame) config_.requestFrame();
}
```

见 `core/src/application.cpp:116`。

`config_.requestFrame` 是平台注入的回调。core 只表达“需要一帧”，不知道 Android 使用 Choreographer，也不知道鸿蒙使用什么帧机制。

### 6.2 Android 的异步帧请求

Android 创建 Application 时注入：

```cpp
config.requestFrame = [this] {
    requestFrame();
};
```

后续链路为：

```text
Application.requestFrame()
  → AndroidHost.requestFrame()
  → JNI CallVoidMethod()
  → SceneHostLayout.requestFrame()
  → Choreographer.postFrameCallback()
```

Kotlin 侧使用 `frameScheduled` 合并重复请求：

```kotlin
if (running && !frameScheduled) {
    frameScheduled = true
    choreographer.postFrameCallback(frameCallback)
}
```

见 `platform/android/app/src/main/java/com/svkapp/demo/SceneHostLayout.kt:97`。

因此，同一阶段发生多次状态变化时，可以只等待一次显示帧：

```text
修改文本 + 修改颜色 + 修改布局 + 请求导航
  → 合并为下一次 VSync 的一次画面更新
```

### 6.3 下一帧如何进入 render

VSync 到来后：

```text
Choreographer.frameCallback
  → NativeBridge.nativePrepareFrame()
  → JNI nativePrepareFrame()
  → Application.render()
```

`render()` 负责推进动画、提交剩余导航、布局、生成 Canvas 命令和 Web 快照。真正执行 Android Canvas 绘制发生在之后的系统 `onDraw()` 中。

所以触摸回调里不能直接完成屏幕绘制；它先更新状态，再等待系统提供绘制时机和 Android Canvas。

## 7. 关键：applyPending 有两个触发入口

当前 Application 在两个安全边界调用 `flushNavigation()`：

```text
输入边界：Application.dispatchPointer() 完成输入分发后
帧边界：Application.render() 生成画面时
```

`flushNavigation()` 的实现：

```cpp
void Application::flushNavigation() {
    if (!navigator_.hasPending()) return;
    input_.cancel();
    navigator_.applyPending();
    syncInputRoot();
}
```

见 `core/src/application.cpp:150`。

它保证导航始终按相同顺序提交：

```text
取消旧输入
  → 修改 Route 栈并执行生命周期
  → 把输入根绑定到新的当前 Scene
```

## 8. 点击导航的实际完整时序

### 8.1 T0：收到 Up，登记导航并请求绘制

```text
Application.dispatchPointer(Up)
  → InputDispatcher.dispatch(Up)
  → Button.onPointerEvent(Up)
  → Button.onClick()
  → Scene.navigateTo<DetailScene>()
  → Navigator.requestPush()
      ├─ pendingScene_ = DetailScene
      ├─ pending_ = Push
      └─ requestFrame()，注册 Android 下一帧
```

此时 Choreographer 的回调只是被安排，尚未执行。

### 8.2 T1：输入回调退出，立即提交导航

控制流逐层返回：

```text
onClick 返回
  → Button.onPointerEvent 返回
  → InputDispatcher.dispatch 返回
  → 回到 Application.dispatchPointer
```

随后立即执行：

```cpp
const bool handled = input_.dispatch(event);
flushNavigation();
syncInputRoot();
```

见 `core/src/application.cpp:41`。

所以一次普通按钮点击通常是：

```text
requestPush 保存意图
  → requestFrame 请求后续绘制
  → 输入回调返回
  → dispatchPointer 立即 flushNavigation
  → applyPending 立即切换 Route
```

不需要等 Choreographer 才改变 `activeScene()`。

### 8.3 T2：applyPending 执行 push 生命周期

`Navigator::applyPending()` 的 push 顺序：

```text
旧 HomeScene.onPause()
  → DetailScene.attachRuntime()
  → 分配新 RouteId
  → DetailScene.onStart()
  → Detail Route 入栈
  → DetailScene.onResume()
```

见 `core/src/scene.cpp:46`。

push 后：

```text
Route 栈：[Home Route, Detail Route]
current：DetailScene
HomeScene：保留在栈内，但暂停且不再接收输入
DetailScene：开始接收输入和帧回调
```

首页的计数等语义状态因此可以在返回时恢复。

### 8.4 T3：下一个 VSync 绘制新页面

之后 Android 帧回调到来：

```text
nativePrepareFrame()
  → Application.render()
  → flushNavigation()
```

这次通常已经没有 pending，所以不会重复导航。随后：

```text
DetailScene.onFrame()
  → Detail 根 View measure/layout
  → Detail 根 View draw(mainCanvas)
  → 生成 Overlay 和 Web 快照
  → 返回帧标志
  → 系统 onDraw
  → nativeRender()
  → CanvasRenderer 执行命令
```

最终用户看到 DetailScene。

## 9. 用一张图记住两条链路

```text
                         ┌──────────────────────────────┐
                         │ Android Choreographer        │
                         │ 已注册下一帧，但尚未执行      │
                         └──────────────▲───────────────┘
                                        │
Button Up → onClick → requestPush ──────┴── requestFrame()
                           │
                           │ 保存 pendingScene / Pending::Push
                           ▼
                    onClick 逐层返回
                           │
                           ▼
             Application.dispatchPointer()
                           │
                           ▼
                   flushNavigation()
                           │
                           ▼
                    applyPending()
                           │
                           ▼
                  Detail Route 已入栈
                           │
                           ▼
                 等待之前注册的 VSync
                           │
                           ▼
                  Application.render()
                           │
                           ▼
                    绘制 DetailScene
```

记忆重点：

```text
requestFrame 注册的是“以后的绘制”。
dispatchPointer 末尾提交的是“现在的导航”。
```

## 10. 为什么 render 里仍然需要 flushNavigation

导航来源不只有 Button。

可能的发起者包括：

- 动画结束后自动进入下一页。
- `Scene::onFrame()` 根据页面状态请求返回。
- 已投递到 UI 线程的数据结果触发导航。
- 其他不经过 `dispatchPointer()` 的公共逻辑。

这些路径只能依靠下一次 `render()` 提交 pending。

`render()` 还在 `onFrame()` 前后各检查一次：

```cpp
flushNavigation();
scene = navigator_.current();

scene->onFrame(timeSeconds);

flushNavigation();
scene = navigator_.current();
```

第一次处理进入本帧前已经存在的意图；第二次处理 `onFrame()` 刚产生的意图。第二次提交后重新获取 `scene`，避免继续使用旧 Scene 的 root 布局和绘制。

## 11. 为什么不直接在 onClick 内 applyPending

直接在输入回调内修改 Route 栈，会把对象销毁嵌入尚未退出的调用栈：

```text
Application.dispatchPointer()
  → InputDispatcher.dispatch()
  → Button.onPointerEvent()
  → Button.onClick()
      → 销毁当前 Scene
      → 当前 Button 和 ViewTree 同时被销毁
```

控制流随后仍要从 Button、InputDispatcher 和 Application 逐层返回，并执行必要清理。延迟到输入边界提交，可以把危险的生命周期操作集中到一个位置。

统一提交还带来：

1. **唯一导航写入者**：按钮、系统返回和动画导航都经过 Navigator。
2. **固定生命周期顺序**：输入取消先于 Scene 停止和销毁。
3. **避免容器重入**：生命周期中再次请求导航时，不在旧栈操作中途再次修改同一个 vector。
4. **输入根一致**：提交后立即绑定新 Scene，旧页面事件不会写入新页面。
5. **有界待处理状态**：pending 只有一个槽位，新意图覆盖旧意图，避免无限积压。

`applyPending()` 会先取出当前 action 并清除 `pending_`，再执行生命周期。因此生命周期中产生的新请求不会被本次提交误清除。

## 12. 返回导航复用同一模型

点击 DetailScene 的“返回首页”：

```text
Button Up
  → onClick
  → Scene.navigateBack()
  → Application.popScene()
  → Navigator.requestPop()
  → pending_ = Pop + requestFrame()
  → 输入回调返回
  → flushNavigation()
  → applyPending()
```

pop 生命周期：

```text
DetailScene.onPause()
  → DetailScene.onStop()
  → Detail Route 出栈并销毁
  → HomeScene.onResume()
  → 输入根切回 HomeScene
  → 下一帧重新绘制 HomeScene
```

系统返回也由 Application 在明确边界执行相同的 pop 提交。栈底未消费返回时，才交给 Activity 执行系统默认行为。

## 13. Host 测试为什么没有 Android 也能工作

Host 测试通常不设置 `config.requestFrame`，因此：

```cpp
Application::requestFrame()
```

没有平台回调可执行。

测试仍然能够完成导航，因为：

- 点击测试经过 `dispatchPointer()`，末尾直接提交导航。
- 返回测试经过 `handleBack()`，也会提交导航。
- 测试手动调用 `render()`，帧入口还会检查 pending。

现有测试在点击后立即检查：

```cpp
click(*application, homeDetail, time);
CHECK(application->activeScene()->name() == "detail");
```

这对应输入边界立即提交导航的行为，见 `tests/test_application.cpp:129`。

Host 测试证明核心输入和导航状态机；Android 构建与设备验证负责证明 JNI、VSync、系统 onDraw 和真实点击链路。

## 14. 常见理解偏差

### “requestFrame 会调用 applyPending”

requestFrame 只通知平台安排帧。applyPending 由 flushNavigation 调用，flushNavigation 位于输入边界和帧边界。

### “navigateTo 返回时新 Scene 已经入栈”

navigateTo 内部只完成 requestPush。按钮场景下，新 Scene 在 onClick 返回、dispatchPointer 调用 flushNavigation 后入栈。

### “既然点击后立即提交导航，requestFrame 就多余”

applyPending 只改变逻辑 Route，不会直接更新屏幕。requestFrame 确保新 Scene 随后完成布局、Canvas 命令生成和系统绘制。

### “下一帧 render 会再次 push 同一个 Scene”

第一次 applyPending 已取出并清除 pending。下一帧没有新意图时，flushNavigation 直接返回。

### “pendingScene 一创建就会收到输入”

只有 applyPending 把它放入 Route 栈并成为 current 后，syncInputRoot 才会把输入根切换到它的 ViewTree。

## 15. 推荐阅读顺序

按下面顺序跟代码，先忽略 WebView 和 Overlay：

1. `app/src/home_scene.cpp`：按钮 onClick 如何调用 navigateTo。
2. `core/include/svk/scene.h`：SceneRuntime、navigateTo、Route 和 Navigator 接口。
3. `core/src/scene.cpp`：requestPush 如何保存 pending，applyPending 如何修改栈。
4. `core/src/input.cpp`：Up 如何结束输入会话并进入 Button。
5. `core/src/view.cpp`：Button 如何触发 onClick。
6. `core/src/application.cpp`：dispatchPointer、requestFrame、render、flushNavigation。
7. `platform/android/app/src/main/cpp/android_bridge.cpp`：AndroidHost 如何转发 requestFrame 和 nativePrepareFrame。
8. `platform/android/app/src/main/java/com/svkapp/demo/SceneHostLayout.kt`：Choreographer 如何驱动下一帧。
9. `tests/test_application.cpp`：点击后立即检查导航和返回状态恢复。

## 16. 自测问题

能够不看图回答以下问题，就说明已经掌握主流程：

1. requestPush 返回后，current Scene 为什么可能仍然是 HomeScene？
2. 按钮点击后，applyPending 通常在哪个函数返回之前执行？
3. requestFrame 在 Android 上为什么不会同步调用 render？
4. 如果只在 render 中 flushNavigation，现有点击测试会发生什么变化？
5. 如果只在 dispatchPointer 中 flushNavigation，onFrame 发起的导航会由谁提交？
6. 为什么 applyPending 后必须 syncInputRoot？
7. push 后 HomeScene 的本地计数为什么还能保留？
8. pop 时为什么先取消输入，再销毁 DetailScene？
9. 为什么下一帧 render 不会重复执行上一次 push？
10. 导航完成与画面更新完成分别发生在哪个阶段？

## 17. 最小记忆卡片

```text
Down：固定输入目标。
Up：结束输入会话，Button 触发 onClick。
navigateTo / navigateBack：提交导航意图。
pending：保存尚未提交的 push / pop。
requestFrame：请求平台安排一次画面更新。
dispatchPointer 末尾：输入回调退出后立即提交导航。
render：提交其他来源的导航并生成新帧。
flushNavigation：取消旧输入 → applyPending → 绑定新输入根。
applyPending：真正修改 Route 栈并执行 Scene 生命周期。
VSync + onDraw：把新 Scene 的绘制命令显示到屏幕。
```
