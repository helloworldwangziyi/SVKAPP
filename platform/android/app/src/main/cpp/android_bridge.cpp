#include <jni.h>
#include <android/log.h>

#include "svkapp/create_application.h"
#include "web_input.h"

#include <cmath>
#include <memory>
#include <string>
#include <utility>

namespace {

constexpr const char* kLogTag = "SVKApp";

struct AndroidHost;

// Kotlin 的 Long 是 AndroidHost 的非拥有句柄；仅在 nativeCreate/nativeDestroy 之间有效。
// 所有导出函数都由宿主 UI 线程调用，因此 core、JNI 回调和系统 View 不需要额外加锁。
AndroidHost* host(jlong pointer) {
    return reinterpret_cast<AndroidHost*>(pointer);
}

// 每个 SceneHostLayout 对应一个 AndroidHost，拥有 Application、持久命令缓冲和 Kotlin 宿主全局引用。
// 两个 Canvas 跨帧保存：主画面允许 Web 滚动帧复用，Overlay 每次 prepare 都重建。
struct AndroidHost {
    JavaVM* vm = nullptr;
    jobject view = nullptr;
    jmethodID requestFrameMethod = nullptr;
    jmethodID scrollWebMethod = nullptr;
    jmethodID measureTextMethod = nullptr;
    std::unique_ptr<svk::Application> application;
    svk::Canvas canvas;
    svk::Canvas overlayCanvas;
    uint64_t loggedRoute = 0;

    AndroidHost(JNIEnv* env, jobject hostView, float density) {
        env->GetJavaVM(&vm);
        view = env->NewGlobalRef(hostView);
        jclass type = env->GetObjectClass(hostView);
        requestFrameMethod = env->GetMethodID(type, "requestFrame", "()V");
        scrollWebMethod = env->GetMethodID(type, "syncWebScroll", "(JJFF)V");
        measureTextMethod = env->GetMethodID(type, "measureText", "(Ljava/lang/String;FZ)F");
        env->DeleteLocalRef(type);
        svk::AppConfig config;
        config.density = density;
        config.measureText = [this](const std::string& text, float textSize, bool bold) {
            return measureText(text, textSize, bold);
        };
        config.requestFrame = [this] { requestFrame(); };
        // Android 只提供 AppConfig；首页和全部公共页面均由跨平台入口装配。
        application = svkapp::createApplication(std::move(config));
    }

    ~AndroidHost() {
        application.reset();
        if (vm == nullptr || view == nullptr) return;
        JNIEnv* env = nullptr;
        if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) == JNI_OK) {
            env->DeleteGlobalRef(view);
        }
    }

    float measureText(const std::string& text, float textSize, bool bold) {
        if (vm == nullptr || view == nullptr || measureTextMethod == nullptr) return NAN;
        JNIEnv* env = nullptr;
        if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) return NAN;
        jstring value = env->NewStringUTF(text.c_str());
        if (value == nullptr) {
            env->ExceptionClear();
            return NAN;
        }
        const jfloat width = env->CallFloatMethod(view, measureTextMethod, value, textSize, bold);
        env->DeleteLocalRef(value);
        if (env->ExceptionCheck()) {
            env->ExceptionDescribe();
            env->ExceptionClear();
            return NAN;
        }
        return width;
    }

    void logRoute(const char* stage) {
        if (application == nullptr || application->activeScene() == nullptr) return;
        const uint64_t route = application->currentRouteId();
        if (route == loggedRoute) return;
        loggedRoute = route;
        __android_log_print(ANDROID_LOG_INFO, kLogTag, "route=%llu scene=%s stage=%s",
                            static_cast<unsigned long long>(route),
                            application->activeScene()->name().c_str(), stage);
    }

    void requestFrame() {
        if (vm == nullptr || view == nullptr) return;
        logRoute("requestFrame");
        JNIEnv* env = nullptr;
        if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
            __android_log_write(ANDROID_LOG_ERROR, kLogTag, "requestFrame: JNI environment unavailable");
            return;
        }
        if (requestFrameMethod != nullptr) env->CallVoidMethod(view, requestFrameMethod);
        if (env->ExceptionCheck()) {
            env->ExceptionDescribe();
            env->ExceptionClear();
        }
    }

    // 在 prepare 阶段同步同一帧的 Web 描述。完整帧用 begin/sync/end 界定实例生命周期；
    // 滚动优化帧不增删组件，只更新可见实例的位置和系统内部滚动值。
    void syncWebComponents(JNIEnv* env, bool scrollOnly) {
        if (application == nullptr || view == nullptr) return;
        if (scrollOnly && scrollWebMethod != nullptr) {
            for (const auto& component : application->webComponents()) {
                if (!component.visible()) continue;
                env->CallVoidMethod(view, scrollWebMethod, static_cast<jlong>(component.routeId),
                                    static_cast<jlong>(component.viewId),
                                    component.renderBounds().y, component.nativeScrollY());
                if (env->ExceptionCheck()) return;
            }
            return;
        }
        jclass type = env->GetObjectClass(view);
        jmethodID begin = env->GetMethodID(type, "beginWebFrame", "()V");
        jmethodID sync = env->GetMethodID(type, "syncWebView", "(JJFFFFFFFFLjava/lang/String;FILjava/lang/String;IZZZ)V");
        jmethodID end = env->GetMethodID(type, "endWebFrame", "()V");
        if (begin != nullptr && sync != nullptr && end != nullptr && !env->ExceptionCheck()) {
            env->CallVoidMethod(view, begin);
            for (const auto& component : application->webComponents()) {
                if (env->ExceptionCheck()) break;
                const auto bounds = component.renderBounds();
                const auto& clip = component.clipBounds;
                // 隐藏保留节点不重复提交来源；隐藏准备节点需要来源以提前加载。
                const bool needsSource = component.visible() || component.preload;
                jstring html = env->NewStringUTF(needsSource ? component.html.c_str() : "");
                if (html == nullptr) break;
                jstring url = env->NewStringUTF(needsSource ? component.url.c_str() : "");
                if (url == nullptr) {
                    env->DeleteLocalRef(html);
                    break;
                }
                env->CallVoidMethod(view, sync, static_cast<jlong>(component.routeId),
                                    static_cast<jlong>(component.viewId),
                                    bounds.x, bounds.y, bounds.width, bounds.height,
                                    clip.left(), clip.top(), clip.right(), clip.bottom(),
                                    html, component.nativeScrollY(), static_cast<jint>(component.background), url,
                                    static_cast<jint>(component.inputMode),
                                    static_cast<jboolean>(component.inputEnabled),
                                    static_cast<jboolean>(component.preload),
                                    static_cast<jboolean>(component.transitionPreload));
                env->DeleteLocalRef(url);
                env->DeleteLocalRef(html);
            }
            if (!env->ExceptionCheck()) env->CallVoidMethod(view, end);
        }
        env->DeleteLocalRef(type);
        if (env->ExceptionCheck()) {
            env->ExceptionDescribe();
            env->ExceptionClear();
        }
    }
};

class RendererBridge {
public:
    RendererBridge(JNIEnv* env, jobject renderer) : env_(env), renderer_(renderer) {
        type_ = env_->GetObjectClass(renderer_);
        drawRect_ = method("drawRect", "(FFFFIF)V");
        if (env_->ExceptionCheck()) return;
        drawText_ = method("drawText", "(FFFFLjava/lang/String;IFIZ)V");
        if (env_->ExceptionCheck()) return;
        drawLine_ = method("drawLine", "(FFFFIF)V");
        if (env_->ExceptionCheck()) return;
        pushClip_ = method("pushClip", "(FFFF)V");
        if (env_->ExceptionCheck()) return;
        popClip_ = method("popClip", "()V");
        if (env_->ExceptionCheck()) return;
        pushTranslation_ = method("pushTranslation", "(FF)V");
        if (env_->ExceptionCheck()) return;
        popTranslation_ = method("popTranslation", "()V");
    }

    ~RendererBridge() {
        if (type_ != nullptr) env_->DeleteLocalRef(type_);
    }

    bool valid() const {
        return drawRect_ != nullptr && drawText_ != nullptr && drawLine_ != nullptr &&
               pushClip_ != nullptr && popClip_ != nullptr &&
               pushTranslation_ != nullptr && popTranslation_ != nullptr;
    }

    void operator()(const svk::DrawRect& command) const {
        env_->CallVoidMethod(renderer_, drawRect_, command.bounds.left(), command.bounds.top(),
                             command.bounds.right(), command.bounds.bottom(),
                             static_cast<jint>(command.color.value), command.cornerRadius);
    }

    void operator()(const svk::DrawText& command) const {
        jstring text = env_->NewStringUTF(command.text.c_str());
        env_->CallVoidMethod(renderer_, drawText_, command.bounds.left(), command.bounds.top(),
                             command.bounds.right(), command.bounds.bottom(), text,
                             static_cast<jint>(command.color.value), command.textSize,
                             static_cast<jint>(command.align), static_cast<jboolean>(command.bold));
        env_->DeleteLocalRef(text);
    }

    void operator()(const svk::DrawLine& command) const {
        env_->CallVoidMethod(renderer_, drawLine_, command.from.x, command.from.y,
                             command.to.x, command.to.y, static_cast<jint>(command.color.value),
                             command.strokeWidth);
    }

    void operator()(const svk::PushClip& command) const {
        env_->CallVoidMethod(renderer_, pushClip_, command.bounds.left(), command.bounds.top(),
                             command.bounds.right(), command.bounds.bottom());
    }

    void operator()(const svk::PopClip&) const {
        env_->CallVoidMethod(renderer_, popClip_);
    }

    void operator()(const svk::PushTranslation& command) const {
        env_->CallVoidMethod(renderer_, pushTranslation_, command.x, command.y);
    }

    void operator()(const svk::PopTranslation&) const {
        env_->CallVoidMethod(renderer_, popTranslation_);
    }

private:
    jmethodID method(const char* name, const char* signature) {
        return env_->GetMethodID(type_, name, signature);
    }

    JNIEnv* env_;
    jobject renderer_;
    jclass type_ = nullptr;
    jmethodID drawRect_ = nullptr;
    jmethodID drawText_ = nullptr;
    jmethodID drawLine_ = nullptr;
    jmethodID pushClip_ = nullptr;
    jmethodID popClip_ = nullptr;
    jmethodID pushTranslation_ = nullptr;
    jmethodID popTranslation_ = nullptr;
};

bool drawCanvas(JNIEnv* env, jobject renderer, const svk::Canvas& canvas) {
    RendererBridge bridge(env, renderer);
    if (!bridge.valid()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
        return false;
    }
    for (const auto& command : canvas.commands()) {
        std::visit(bridge, command);
        if (env->ExceptionCheck()) {
            env->ExceptionDescribe();
            env->ExceptionClear();
            return false;
        }
    }
    return true;
}

svk::PointerAction pointerAction(jint action) {
    switch (action) {
        case 0: return svk::PointerAction::Down;
        case 1: return svk::PointerAction::Move;
        case 2: return svk::PointerAction::Up;
        default: return svk::PointerAction::Cancel;
    }
}

} // namespace

// 句柄只由 SceneHostLayout 创建和销毁；销毁前必须停帧，销毁后立即清零，禁止迟到回调再解引用。
extern "C" JNIEXPORT jlong JNICALL
Java_com_svkapp_demo_NativeBridge_nativeCreate(JNIEnv* env, jclass, jobject view, jfloat density) {
    return reinterpret_cast<jlong>(new AndroidHost(env, view, density));
}

extern "C" JNIEXPORT void JNICALL
Java_com_svkapp_demo_NativeBridge_nativeDestroy(JNIEnv*, jclass, jlong pointer) {
    delete host(pointer);
}

extern "C" JNIEXPORT void JNICALL
Java_com_svkapp_demo_NativeBridge_nativeSetViewport(
    JNIEnv*, jclass, jlong pointer, jfloat width, jfloat height,
    jfloat left, jfloat top, jfloat right, jfloat bottom) {
    if (auto* value = host(pointer)) {
        value->application->setViewport(width, height, svk::Insets{left, top, right, bottom});
    }
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_svkapp_demo_NativeBridge_nativeTouch(
    JNIEnv*, jclass, jlong pointer, jint action, jint pointerId,
    jfloat x, jfloat y, jdouble timeSeconds) {
    auto* value = host(pointer);
    if (value == nullptr) return JNI_FALSE;
    const bool handled = value->application->dispatchPointer(svk::PointerEvent{
        pointerAction(action), pointerId, svk::Point{x, y}, timeSeconds});
    if (action != 1) {
        __android_log_print(ANDROID_LOG_INFO, kLogTag,
                            "pointer action=%d id=%d x=%.1f y=%.1f handled=%d route=%llu scene=%s",
                            static_cast<int>(action), static_cast<int>(pointerId),
                            static_cast<double>(x), static_cast<double>(y), handled ? 1 : 0,
                            static_cast<unsigned long long>(value->application->currentRouteId()),
                            value->application->activeScene()->name().c_str());
    }
    return handled ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_svkapp_demo_NativeBridge_nativeWebTouch(
    JNIEnv*, jclass, jlong pointer, jint action, jint pointerId,
    jfloat x, jfloat y, jdouble timeSeconds, jint hit) {
    auto* value = host(pointer);
    if (value == nullptr) return static_cast<jint>(svk::GestureOwner::Web);
    const svk::PointerEvent event{pointerAction(action), pointerId, svk::Point{x, y}, timeSeconds};
    return static_cast<jint>(value->application->dispatchWebPointer(event, static_cast<svk::WebHit>(hit)));
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_svkapp_demo_NativeBridge_nativeWebInputScript(JNIEnv* env, jclass) {
    return env->NewStringUTF(svk::platform::kWebInputScript);
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_svkapp_demo_NativeBridge_nativeSetWebDocumentHeight(
    JNIEnv*, jclass, jlong pointer, jlong routeId, jlong viewId, jfloat height) {
    auto* value = host(pointer);
    return value != nullptr && value->application->setWebDocumentHeight(
        static_cast<svk::RouteId>(routeId), static_cast<svk::ViewId>(viewId), height) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_svkapp_demo_NativeBridge_nativeWebViewsPrepared(
    JNIEnv*, jclass, jlong pointer, jlong routeId) {
    auto* value = host(pointer);
    const bool accepted = value != nullptr && value->application->notifyPlatformPrepared(
        static_cast<svk::RouteId>(routeId));
    __android_log_print(ANDROID_LOG_INFO, kLogTag, "web_prepared route=%lld accepted=%d",
                        static_cast<long long>(routeId), accepted ? 1 : 0);
    return accepted ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_svkapp_demo_NativeBridge_nativeHandleBack(JNIEnv*, jclass, jlong pointer) {
    auto* value = host(pointer);
    if (value == nullptr) return JNI_FALSE;
    const bool handled = value->application->handleBack();
    __android_log_print(ANDROID_LOG_INFO, kLogTag, "systemBack handled=%d route=%llu scene=%s",
                        handled ? 1 : 0,
                        static_cast<unsigned long long>(value->application->currentRouteId()),
                        value->application->activeScene()->name().c_str());
    return handled ? JNI_TRUE : JNI_FALSE;
}

// 第一阶段：在一次 VSync 回调中推进 core，并保存主 Canvas、Overlay 和 Web 的一致快照。
// 第二阶段由 nativeRender/nativeRenderOverlay 在系统 onDraw 中执行保存的命令，不再次推进状态。
extern "C" JNIEXPORT jint JNICALL
Java_com_svkapp_demo_NativeBridge_nativePrepareFrame(
    JNIEnv* env, jclass, jlong pointer, jdouble timeSeconds) {
    auto* value = host(pointer);
    if (value == nullptr) return 0;
    bool scrollOnly = false;
    const bool needsFrame = value->application->render(value->canvas, timeSeconds, &value->overlayCanvas, &scrollOnly);
    value->logRoute("render");
    value->syncWebComponents(env, scrollOnly);
    // 与 NativeBridge 的帧标志一致：bit 0 请求下一帧，bit 1 要求主 View 完整重绘。
    // Web 滚动优化帧省略 bit 1；Overlay 无论哪种模式都独立提交。
    return (needsFrame ? 1 : 0) | (scrollOnly ? 0 : 2);
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_svkapp_demo_NativeBridge_nativeRender(JNIEnv* env, jclass, jlong pointer, jobject renderer) {
    auto* value = host(pointer);
    if (value == nullptr) return JNI_FALSE;
    return drawCanvas(env, renderer, value->canvas) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_svkapp_demo_NativeBridge_nativeRenderOverlay(
    JNIEnv* env, jclass, jlong pointer, jobject renderer) {
    auto* value = host(pointer);
    if (value == nullptr) return JNI_FALSE;
    return drawCanvas(env, renderer, value->overlayCanvas) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL
Java_com_svkapp_demo_NativeBridge_nativeOnPause(JNIEnv*, jclass, jlong pointer) {
    if (auto* value = host(pointer)) value->application->onPause();
}

extern "C" JNIEXPORT void JNICALL
Java_com_svkapp_demo_NativeBridge_nativeOnResume(JNIEnv*, jclass, jlong pointer) {
    if (auto* value = host(pointer)) value->application->onResume();
}
