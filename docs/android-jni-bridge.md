# Android JNI 桥接：对象、引用、句柄与双向调用

## 1. 学习目标

读完本文，应能独立回答：

1. Kotlin `external fun` 如何找到 C++ 函数？
2. `JNIEnv*`、`jclass`、`jobject`、`jmethodID` 分别是什么？
3. 为什么 `AndroidHost::view` 指向 `SceneHostLayout`？
4. `NewGlobalRef()` 为什么可以跨 JNI 调用保存 Kotlin 对象？
5. `CallVoidMethod(view, requestFrameMethod)` 为什么等价于调用 Kotlin `requestFrame()`？
6. Kotlin 为什么使用 `Long` 保存 C++ `AndroidHost*`？
7. `JavaVM` 和 `JNIEnv` 有什么区别？
8. native 对象销毁时，为什么必须同时停止回调并清零 `nativePointer`？

点击导航与帧调度的业务时序见 [点击导航全流程](click-navigation-flow.md)。本文重点解释其中的 Kotlin/JNI 机制。

## 2. 一句话总览

Android 桥通过两个方向的对象句柄形成双向调用：

```text
Kotlin → C++：携带 nativePointer，JNI 恢复 AndroidHost*
C++ → Kotlin：携带 jobject view，JNI 调用 SceneHostLayout 方法
```

两个核心对象分别是：

```text
Kotlin SceneHostLayout：系统 View、输入、Choreographer、WebView
C++ AndroidHost：Application、Canvas、JNI 引用和方法 ID
```

## 3. 整体对象关系

```text
┌──────────────────────────────┐
│ Kotlin SceneHostLayout       │
│                              │
│ nativePointer: Long ─────────┼──────┐
│ requestFrame()               │      │
└──────────────▲───────────────┘      │
               │                      │
               │                      ▼
               │              ┌───────────────────┐
               │              │ C++ AndroidHost   │
               │              │                   │
               │              │ Application       │
               └──────────────┤ view: jobject     │
                              └───────────────────┘
```

这里有两种容易混淆的“指针”：

| 位置 | 名称 | 用途 |
| --- | --- | --- |
| Kotlin | `nativePointer: Long` | 找到 C++ `AndroidHost` |
| C++ | `view: jobject` | 找到 Kotlin `SceneHostLayout` |

Kotlin 不理解 C++ 指针指向的对象结构，只保存并原样传回。C++ 也不能像普通 C++ 对象一样直接调用 `jobject` 的成员，需要通过 JNI。

## 4. Kotlin 基础

### 4.1 class 和 object

```kotlin
class SceneHostLayout(context: Context) : FrameLayout(context)
```

`class` 表示可以创建多个实例。当前 Activity 创建一个 SceneHostLayout 作为物理宿主。

```kotlin
object NativeBridge
```

`object` 是 Kotlin 单例声明，因此可以直接调用：

```kotlin
NativeBridge.nativeCreate(...)
```

不需要先手动构造 NativeBridge。

### 4.2 init 块

```kotlin
object NativeBridge {
    init {
        System.loadLibrary("svkapp")
    }
}
```

第一次使用 NativeBridge 时执行 `init`，加载 Android 动态库：

```text
libsvkapp.so
```

这个动态库包含 JNI 桥、core、app 和公共 C++ Scene 实现。

SceneHostLayout 自己也有 `init` 块，用于创建系统 View、调用 nativeCreate 并绑定 native 句柄。

### 4.3 this 指向谁

SceneHostLayout 初始化时：

```kotlin
nativePointer = NativeBridge.nativeCreate(
    this,
    resources.displayMetrics.density
)
```

见 `platform/android/app/src/main/java/com/svkapp/demo/SceneHostLayout.kt:44`。

这里的 `this` 是正在初始化的 SceneHostLayout。虽然方法接收者是 NativeBridge，但参数的语义仍由外层 SceneHostLayout 决定：

```text
NativeBridge.nativeCreate(this, density)
                         └── SceneHostLayout 当前实例
```

### 4.4 external fun

```kotlin
@JvmStatic
external fun nativeCreate(host: SceneHostLayout, density: Float): Long
```

见 `platform/android/app/src/main/java/com/svkapp/demo/NativeBridge.kt:11`。

`external` 表示函数体由 native 动态库提供。调用过程为：

```text
Kotlin nativeCreate()
  → JVM 识别 native 方法
  → 在已加载的 libsvkapp.so 中查找 JNI 导出函数
  → 进入 C++
```

### 4.5 @JvmStatic

NativeBridge 是 Kotlin object。`@JvmStatic` 生成适合 Java 静态调用的 JVM 方法，因此对应 JNI 函数第二个参数是 `jclass`。

如果没有这个静态约定，实例 native 方法通常对应第二个 `jobject` 接收者参数。

## 5. JNI 函数名和导出标记

C++ 函数：

```cpp
extern "C" JNIEXPORT jlong JNICALL
Java_com_svkapp_demo_NativeBridge_nativeCreate(
    JNIEnv* env,
    jclass,
    jobject view,
    jfloat density
);
```

函数名可以拆成：

```text
Java_ + com_svkapp_demo + _NativeBridge + _nativeCreate
```

分别对应：

```text
package com.svkapp.demo
NativeBridge
nativeCreate
```

声明各部分的作用：

| 标记 | 作用 |
| --- | --- |
| `extern "C"` | 使用 C 链接规则，避免 C++ 名称修饰改变导出符号 |
| `JNIEXPORT` | 从动态库导出函数，供 JVM 查找 |
| `JNICALL` | 使用 JNI 约定的调用方式 |
| `jlong` | 对应 Kotlin `Long` 返回值 |

当前工程通过固定 JNI 函数名进行静态绑定，没有使用 `RegisterNatives()` 动态注册。

## 6. JNI 参数逐个解释

以 nativeCreate 为例：

```cpp
JNIEnv* env,
jclass,
jobject view,
jfloat density
```

对应关系：

| C++ 参数 | 来源与含义 |
| --- | --- |
| `JNIEnv* env` | JVM 提供的当前线程 JNI 环境 |
| `jclass` | NativeBridge.class，因为方法是静态 native 方法 |
| `jobject view` | Kotlin 第一个业务参数 `host: SceneHostLayout` |
| `jfloat density` | Kotlin 第二个业务参数 `density: Float` |

第二个 `jclass` 没有使用，所以省略参数名。

常见 Kotlin/JNI 类型映射：

| Kotlin 类型 | JNI 类型 | 含义 |
| --- | --- | --- |
| `Int` | `jint` | 32 位整数 |
| `Long` | `jlong` | 64 位整数 |
| `Float` | `jfloat` | 32 位浮点数 |
| `Double` | `jdouble` | 64 位浮点数 |
| `Boolean` | `jboolean` | 布尔值 |
| `String` | `jstring` | Java 字符串引用 |
| 任意对象 | `jobject` | Java/Kotlin 对象引用 |
| `Unit` / Java `void` | `void` | 无返回值 |

对象参数传递 JVM 对象引用，数值参数传递数值。

## 7. 为什么 view 是 SceneHostLayout

结论来自完整参数链，而不是变量名：

```text
SceneHostLayout init 中的 this
  → NativeBridge.nativeCreate(host)
  → JNI nativeCreate(jobject view)
  → AndroidHost 构造参数 hostView
  → AndroidHost::view
```

JNI 创建函数：

```cpp
return reinterpret_cast<jlong>(
    new AndroidHost(env, view, density)
);
```

见 `platform/android/app/src/main/cpp/android_bridge.cpp:232`。

AndroidHost 构造：

```cpp
AndroidHost(JNIEnv* env, jobject hostView, float density) {
    env->GetJavaVM(&vm);
    view = env->NewGlobalRef(hostView);
    // ...
}
```

见 `platform/android/app/src/main/cpp/android_bridge.cpp:35`。

因此，AndroidHost::view 保存的是同一个 Kotlin SceneHostLayout 的 JNI 全局引用。

还有一项运行时证据：

```cpp
jclass type = env->GetObjectClass(hostView);
requestFrameMethod = env->GetMethodID(type, "requestFrame", "()V");
```

方法 ID 直接从 hostView 的实际运行时类中查找。当前实际类就是 SceneHostLayout。

## 8. jobject 与 JNIEnv

### 8.1 jobject

`jobject` 是 JVM 交给本地代码的对象句柄。C++ 使用 JNI 接口操作它：

```cpp
env->GetObjectClass(view);
env->GetMethodID(...);
env->CallVoidMethod(view, method);
```

不能把它当成 C++ 类指针写：

```cpp
view->requestFrame();
```

因为 view 指向 JVM 管理的对象，不是具有 C++ 方法表的 AndroidHost。

### 8.2 JNIEnv

`JNIEnv*` 提供当前线程的 JNI 操作接口，例如：

```cpp
NewGlobalRef
DeleteGlobalRef
GetObjectClass
GetMethodID
CallVoidMethod
NewStringUTF
ExceptionCheck
```

JNIEnv 与线程绑定，不能把它当作可任意跨线程共享的普通全局指针。

### 8.3 JavaVM

`JavaVM*` 表示整个 JVM，可以由 AndroidHost 长期保存。之后通过：

```cpp
vm->GetEnv(..., JNI_VERSION_1_6)
```

获取当前线程的 JNIEnv。

记忆方式：

```text
JavaVM：整个 Java 虚拟机。
JNIEnv：当前线程操作 JVM 的接口。
```

当前 AndroidHost 的公共调用都在 UI 线程顺序执行，没有额外创建 JNI 工作线程。

## 9. 局部引用与全局引用

nativeCreate 的参数 `jobject view` 是当前 native 调用中的局部引用。AndroidHost 需要在以后其他 JNI 调用中继续访问这个 Kotlin 对象，因此使用：

```cpp
view = env->NewGlobalRef(hostView);
```

全局引用具有以下特征：

1. 仍指向原来的 SceneHostLayout。
2. 可以跨多次 JNI 调用使用。
3. 持有期间阻止 JVM 回收该对象。
4. 不再需要时必须 DeleteGlobalRef。

析构时：

```cpp
env->DeleteGlobalRef(view);
```

NewGlobalRef 不复制 SceneHostLayout，也不改变其类型，只创建一个可长期持有的 JVM 引用。

## 10. GetObjectClass 和 GetMethodID

### 10.1 GetObjectClass

```cpp
jclass type = env->GetObjectClass(hostView);
```

相当于获取：

```kotlin
hostView.javaClass
```

当前结果为 SceneHostLayout.class。

需要区分：

```text
nativeCreate 第二个 jclass 参数 → NativeBridge.class
GetObjectClass(hostView)        → SceneHostLayout.class
```

### 10.2 GetMethodID

```cpp
requestFrameMethod = env->GetMethodID(
    type,
    "requestFrame",
    "()V"
);
```

三个参数分别表示：

```text
type            查找方法的类
requestFrame    方法名
()V             JVM 方法签名
```

`()V` 表示无参数、返回 void，对应 Kotlin：

```kotlin
fun requestFrame(): Unit
```

`jmethodID` 是方法句柄。保存后可以避免每次请求帧都按名称重新查找。

常见 JVM 类型标记：

```text
I  Int
J  Long
F  Float
D  Double
Z  Boolean
V  void
Ljava/lang/String;  String
```

对象类型以 `L` 开始、以 `;` 结束，包名使用 `/`。数组签名以 `[` 开始。

示例：

```text
()J                 无参数，返回 Long
(JFF)V              Long、Float、Float 参数，返回 void
(Ljava/lang/String;)V  String 参数，返回 void
```

## 11. CallVoidMethod 做了什么

```cpp
if (requestFrameMethod != nullptr) {
    env->CallVoidMethod(view, requestFrameMethod);
}
```

两个主要参数是：

```text
view                方法接收对象
requestFrameMethod  要调用的方法
```

当前等价于：

```kotlin
sceneHostLayout.requestFrame()
```

调用本身是同步的：

```text
C++ CallVoidMethod
  → 进入 Kotlin requestFrame
  → Kotlin 执行并返回
  → 回到 C++ 下一行
```

但 Kotlin 内部：

```kotlin
choreographer.postFrameCallback(frameCallback)
```

只注册未来的显示帧回调。因此：

```text
C++ → Kotlin requestFrame：同步调用
Kotlin → Choreographer：异步帧调度
```

JNI 方法调用还可能携带 JVM 异常，所以 AndroidHost 后续检查 ExceptionCheck，并按当前策略记录和清理异常。JVM 异常不会自动转换成普通 C++ 异常。

## 12. Kotlin 为什么用 Long 保存 C++ 指针

### 12.1 创建时返回句柄

```cpp
new AndroidHost(env, view, density)
```

返回 `AndroidHost*`。JNI 将其转换为：

```cpp
reinterpret_cast<jlong>(...)
```

Kotlin 保存：

```kotlin
nativePointer = NativeBridge.nativeCreate(...)
```

此时 nativePointer 是 C++ AndroidHost 的不透明句柄。

### 12.2 当前 arm64 环境的大小

当前工程 ABI：

```kotlin
abiFilters += listOf("arm64-v8a")
```

见 `platform/android/app/build.gradle.kts:18`。

在当前 arm64 环境：

```text
AndroidHost*：64 位，8 字节
jlong：       64 位，8 字节
Kotlin Long： 64 位，8 字节
```

因此 Long 能保存完整指针位模式。C++ 指针大小由 native ABI 和进程架构决定，不由 Kotlin 决定。

在 32 位 native ABI 上，指针通常为 4 字节，JNI 仍可统一使用 8 字节 jlong 作为跨 ABI 的固定句柄类型。

### 12.3 reinterpret_cast 不复制对象

假设 C++ 对象地址为：

```text
0x0000007001234560
```

创建时：

```text
AndroidHost*
  → reinterpret_cast<jlong>
  → Kotlin Long 保存相同位模式
```

使用时：

```text
Kotlin Long
  → 原样传回 JNI
  → reinterpret_cast<AndroidHost*>
  → 原来的 AndroidHost*
```

转换只改变指针值的表示，不复制、不移动 AndroidHost。

### 12.4 Kotlin 不解释地址数值

Kotlin 不对 nativePointer 做地址运算或大小比较，只负责保存和传回。Long 的有符号解释不改变这一用途；关键是位模式原样往返。

Kotlin Long 也不会自动管理 C++ 对象生命周期，因此 new/delete 必须配对。

## 13. nativePointer 如何找回 AndroidHost

JNI 辅助函数：

```cpp
AndroidHost* host(jlong pointer) {
    return reinterpret_cast<AndroidHost*>(pointer);
}
```

见 `platform/android/app/src/main/cpp/android_bridge.cpp:19`。

例如 Kotlin 调用：

```kotlin
NativeBridge.nativeSetViewport(nativePointer, ...)
```

JNI 恢复：

```cpp
if (auto* value = host(pointer)) {
    value->application->setViewport(...);
}
```

于是形成：

```text
Kotlin nativePointer
  → jlong pointer
  → AndroidHost*
  → Application
```

`0L` 对应 nullptr，表示没有有效 AndroidHost。Kotlin 销毁后将 nativePointer 清零，防止后续把旧地址当作有效句柄。

## 14. 完整的双向调用过程

### 14.1 创建阶段

```text
1. Activity 创建 SceneHostLayout
2. SceneHostLayout.init 调用 NativeBridge.nativeCreate(this, density)
3. NativeBridge 加载 libsvkapp.so
4. JVM 进入 JNI nativeCreate
5. jobject view 指向 SceneHostLayout
6. new AndroidHost
7. AndroidHost 用 NewGlobalRef 保存 SceneHostLayout
8. GetObjectClass 得到 SceneHostLayout.class
9. GetMethodID 找到 requestFrame()
10. AndroidHost 创建公共 C++ Application
11. nativeCreate 将 AndroidHost* 转为 jlong 返回
12. Kotlin 保存为 nativePointer
```

完成后：

```text
SceneHostLayout.nativePointer → AndroidHost
AndroidHost.view              → SceneHostLayout
```

### 14.2 C++ 请求 Kotlin 安排帧

```text
Scene.invalidate()
  → Application.requestFrame()
  → config_.requestFrame()
  → AndroidHost.requestFrame()
  → CallVoidMethod(view, requestFrameMethod)
  → SceneHostLayout.requestFrame()
  → Choreographer.postFrameCallback()
```

这里使用 AndroidHost::view 找到 Kotlin。

### 14.3 Kotlin 请求 C++ 准备帧

```text
Choreographer.frameCallback
  → NativeBridge.nativePrepareFrame(nativePointer, time)
  → host(nativePointer)
  → AndroidHost*
  → Application.render()
```

这里使用 SceneHostLayout.nativePointer 找回 C++。

## 15. 生命周期与失效规则

C++ 对象创建和销毁：

```cpp
// nativeCreate
new AndroidHost(...)

// nativeDestroy
delete host(pointer)
```

AndroidHost 析构顺序：

```text
释放 Application
  → Scene / ViewTree 析构
  → 释放 SceneHostLayout GlobalRef
```

Kotlin 销毁顺序：

```text
停止 Choreographer
  → 停止触摸和 Web 高度回报
  → 销毁 WebView
  → 清除 Overlay native 句柄
  → nativeDestroy
  → nativePointer = 0L
```

delete 后旧 Long 只是悬空地址。再次解引用会产生未定义行为，所以停止回调、销毁和清零必须作为同一个生命周期协议执行。

## 16. 示例：C++ 字符串如何返回 Kotlin

`platform/web_input.h` 定义共享 JavaScript：

```cpp
inline constexpr char kWebInputScript[] = R"JS(
(function (coordinated) {
  // ...
})
)JS";
```

Android JNI 导出：

```cpp
return env->NewStringUTF(svk::platform::kWebInputScript);
```

见 `platform/android/app/src/main/cpp/android_bridge.cpp:279`。

过程：

```text
C++ const char[]
  → NewStringUTF
  → jstring
  → Kotlin String
```

Kotlin 再将脚本拼接为函数调用并交给 WebView：

```kotlin
view.evaluateJavascript(
    "${NativeBridge.nativeWebInputScript()}($coordinated)",
    null
)
```

include 只让编译器看到字符串定义，evaluateJavascript 才执行网页注入。

## 17. 常见理解偏差

### “jobject 是 C++ 对象指针”

jobject 是 JVM 对象引用，通过 JNIEnv 操作。AndroidHost* 才是 C++ 指针。

### “nativeCreate 的 jclass 是 SceneHostLayout.class”

第二个 jclass 来自静态 native 方法所在类，即 NativeBridge.class。SceneHostLayout.class 来自 GetObjectClass(hostView)。

### “NewGlobalRef 创建了一个新 SceneHostLayout”

它只创建新的 JNI 全局引用，仍指向同一个 Kotlin 对象。

### “CallVoidMethod 会异步执行 Kotlin”

JNI 方法调用本身同步返回。异步部分来自 Kotlin 内部的 Choreographer.postFrameCallback。

### “Kotlin Long 会自动释放 C++ 对象”

Long 只是句柄值。nativeDestroy 中的 delete 才释放 AndroidHost。

### “所有平台上的指针都天然是 8 字节”

指针大小由 native ABI 决定。当前 arm64 是 8 字节；jlong 固定为 8 字节，用于统一保存句柄。

## 18. 推荐阅读顺序

1. `platform/android/app/src/main/java/com/svkapp/demo/NativeBridge.kt`：Kotlin native 声明。
2. `platform/android/app/src/main/java/com/svkapp/demo/SceneHostLayout.kt`：nativeCreate 的 this 和 nativePointer。
3. `platform/android/app/src/main/cpp/android_bridge.cpp`：JNI 参数、AndroidHost、NewGlobalRef、GetMethodID。
4. 同一文件中的 nativeCreate/nativeDestroy：new、delete 和 jlong 往返。
5. 同一文件中的 requestFrame/nativePrepareFrame：双向调用。
6. `platform/android/app/src/main/cpp/CMakeLists.txt`：libsvkapp、头文件路径和 native 链接。
7. `platform/web_input.h`：jstring 和共享 Web 脚本示例。

## 19. 自测问题

1. Kotlin external fun 的函数体在哪里？
2. System.loadLibrary("svkapp") 加载的实际文件名是什么？
3. nativeCreate 第二个 jclass 和第三个 jobject 分别表示什么？
4. 如何从 Kotlin 调用点证明 AndroidHost::view 是 SceneHostLayout？
5. 为什么需要 NewGlobalRef，而不是永久保存局部 jobject？
6. GetObjectClass(hostView) 与 nativeCreate 的 jclass 参数有什么区别？
7. "()V" 表示什么方法？
8. CallVoidMethod(view, requestFrameMethod) 的接收对象是谁？
9. JavaVM 与 JNIEnv 哪个与线程绑定？
10. Kotlin nativePointer 和 AndroidHost::view 分别用于哪个调用方向？
11. 为什么当前 arm64 环境可以使用 Long 保存 AndroidHost*？
12. nativeDestroy 后为什么必须清零 nativePointer？

## 20. 最小记忆卡片

```text
external fun：Kotlin 声明，C++ 提供实现。
System.loadLibrary：加载 libsvkapp.so。
JNIEnv：当前线程的 JNI 操作接口。
jclass：Java/Kotlin 类引用。
jobject：Java/Kotlin 对象引用。
jmethodID：JVM 方法句柄。
NewGlobalRef：跨 JNI 调用保存 JVM 对象引用。
CallVoidMethod：从 C++ 调用 Kotlin/Java 实例方法。
AndroidHost::view：C++ → SceneHostLayout。
nativePointer: Long：Kotlin → AndroidHost。
jlong：固定 64 位句柄；当前 arm64 指针也是 64 位。
nativeCreate：new AndroidHost 并返回句柄。
nativeDestroy：delete AndroidHost，随后 Kotlin 句柄清零。
```
