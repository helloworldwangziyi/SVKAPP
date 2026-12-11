# AGENTS.md

本文件约束 SVKApp 新工程内的实现、验证和文档维护。

## 1. 项目基线

- 本项目是全新跨三平台 App 框架，不是旧 `SVK` 的迁移版本。
- 旧 `SVK` 及其中提及的参考工程只读，不复制其源码、接口、平台宿主、构建脚本或第三方依赖。
- 不保留旧 `IApp`、`IRasterSurface`、`ILinkedLayout`、`LinkedPageState`、`SurfaceHost` 等类型的兼容层；新 API 只由本产品需求决定。
- 产品目标见 `docs/product-requirements.md`，架构边界见 `docs/architecture.md`，交付顺序见 `docs/demo-roadmap.md`。
- 技术选型未确定前，不声称某一渲染后端、系统组件或第三平台已经支持。
- 除平台适配层外，应用入口、Scene、View、输入、导航和业务实现全部使用同一份 C++；双端必须调用同一个 C++ `createApplication()`，不得分别维护业务启动流程。
- 操作系统引导壳允许不同：平台层使用各端原生实现，Android 使用 Kotlin Activity、系统 View 与 JNI，鸿蒙使用 ArkTS Ability/XComponent 与 C++ N-API。Kotlin/ArkTS 只能承担平台适配，不得包含公共页面、导航或业务规则。

## 2. 实现边界

- 页面与业务代码依赖公共 core，平台适配也依赖公共 core；core 不依赖平台界面类型。
- Scene 是完整逻辑界面和最小导航单位，ViewNode 是页内布局/交互单位，Surface 或系统组件只是底层资源。
- 导航父子与布局父子必须分离，RouteId、SceneId、ViewId 和渲染资源身份不能混用。
- 普通自绘 View 不逐一映射为系统 View 或独立 Surface。
- 绘制、布局阶段只读取一致状态快照，不处理业务输入、请求网络或直接操作平台资源。
- 原始输入只经平台适配进入输入分发器；点击、滚动和拖动必须具有唯一整段手势归属。
- 多 View 联动共享同一状态和帧提交，不分别推进滚动或动画。
- 同一次导航或转场只能有一个结果写入者、一个动画时钟和一个输入门控来源。
- 不引入完整 Flutter 三棵树、动态 DSL、代码生成器、无差别 EventBus 或无界页面/资源缓存。
- 首版保持 UI 状态、导航和平台对象的明确单线程所有权；异步回调必须可失效，不在公共方法中零散加锁。

## 3. 依赖与代码风格

- 新依赖必须先确认确有需要、版本、构建方式和许可证，再说明并引入；不得因为常用而默认添加。
- 实施语言、构建工具和目录结构按已确认的技术决策执行，不照搬旧工程。
- 公共接口注释必须说明所有权、调用线程、调用顺序、生命周期和失败语义；注释以中文为主，标识符和日志字段使用英文。
- 只写代码无法直接表达的契约和原因，不添加逐行复述代码的噪声注释。
- 修改行为时同步更新相关注释和文档，不保留描述旧实现的文字。

## 4. 验证纪律

标准 host 验证：

```bash
cmake -S . -B build/host
cmake --build build/host
ctest --test-dir build/host --output-on-failure
```

Android 验证（需要 JDK 17 和 Android SDK/NDK）：

```bash
cd platform/android
export JAVA_HOME=/Users/wangziyi/Library/Java/JavaVirtualMachines/jbr-17.0.14/Contents/Home
export ANDROID_HOME=/Users/wangziyi/Library/Android/sdk
./gradlew assembleDebug lintDebug --no-daemon
```

鸿蒙验证（需要 DevEco Studio 及 SDK）：

```bash
cd platform/harmony
export DEVECO_SDK_HOME=/Applications/DevEco-Studio.app/Contents/sdk
export JAVA_HOME=/Applications/DevEco-Studio.app/Contents/jbr/Contents/Home
/Applications/DevEco-Studio.app/Contents/tools/hvigor/bin/hvigorw assembleHap --no-daemon
```

当前工程的 `default` 产品已关联本机 HarmonyOS 调试签名，签名材料引用 `~/.ohos/config`，不得复制或提交私钥。更换设备或签名失效时需通过 DevEco/Huawei 为 `com.svkapp.demo` 重新配置；无有效签名时只能得到未签名 HAP，OpenHarmony 公共调试 Profile 不一定被商用 HarmonyOS 设备接受。

- 区分 host 自动测试、平台构建和真实设备行为验证；构建通过不等于设备验证通过。
- 核心布局、输入、导航和状态逻辑需要 host 回归；系统合成、真实命中、滚动、转场和生命周期必须在设备上验证。
- 每个阶段交付可运行结果、验证证据和未验证事项，不用静态画面、导入成功或编译成功代替完整交互链路。
- 测试失败或相关验证未执行时不得宣称完成；不修复无关既有失败，但要明确报告。
- 构建和测试后检查工作区，清理本次生成且不需要保留的文件，不删除来源不明或用户已有文件。

## 5. 修改与提交

- 每次修改后不要直接提交。只有用户当前请求明确要求创建提交时，才可执行 `git add` 和 `git commit`，提交前说明范围和验证结果。
- 不主动执行 `git push`、`git reset`、`git rebase`、`git commit --amend` 或历史改写。
- 不覆盖或回退用户已有修改，不混入无关改动。
- 每阶段结束先提供变更与验证摘要；是否进入后续扩展或提交遵循用户指示。
