#include <jni.h>
#include <android/log.h>

#include "svkapp/create_application.h"
#include "web_input.h"

#include <memory>
#include <string>
#include <utility>

namespace {

constexpr const char* kLogTag = "SVKApp";

struct AndroidHost;

AndroidHost* host(jlong pointer) {
    return reinterpret_cast<AndroidHost*>(pointer);
}

struct AndroidHost {
    JavaVM* vm = nullptr;
    jobject view = nullptr;
    jmethodID requestFrameMethod = nullptr;
    jmethodID scrollWebMethod = nullptr;
    std::unique_ptr<svk::Application> application;
    svk::Canvas canvas;
    svk::Canvas overlayCanvas;
    uint64_t loggedRoute = 0;

    AndroidHost(JNIEnv* env, jobject hostView, float density) {
        env->GetJavaVM(&vm);
        view = env->NewGlobalRef(hostView);
        jclass type = env->GetObjectClass(hostView);
        requestFrameMethod = env->GetMethodID(type, "requestFrame", "()V");
        scrollWebMethod = env->GetMethodID(type, "syncWebScroll", "(JFF)V");
        env->DeleteLocalRef(type);
        svk::AppConfig config;
        config.density = density;
        config.requestFrame = [this] { requestFrame(); };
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

    void syncWebComponents(JNIEnv* env, bool scrollOnly) {
        if (application == nullptr || view == nullptr) return;
        if (scrollOnly && scrollWebMethod != nullptr) {
            for (const auto& component : application->webComponents()) {
                if (!component.visible()) continue;
                env->CallVoidMethod(view, scrollWebMethod, static_cast<jlong>(component.viewId),
                                    component.renderBounds().y, component.nativeScrollY());
                if (env->ExceptionCheck()) return;
            }
            return;
        }
        jclass type = env->GetObjectClass(view);
        jmethodID begin = env->GetMethodID(type, "beginWebFrame", "(J)V");
        jmethodID sync = env->GetMethodID(type, "syncWebView", "(JFFFFFFFFLjava/lang/String;FILjava/lang/String;I)V");
        jmethodID end = env->GetMethodID(type, "endWebFrame", "()V");
        if (begin != nullptr && sync != nullptr && end != nullptr && !env->ExceptionCheck()) {
            env->CallVoidMethod(view, begin, static_cast<jlong>(application->currentRouteId()));
            for (const auto& component : application->webComponents()) {
                if (env->ExceptionCheck()) break;
                const auto bounds = component.renderBounds();
                const auto& clip = component.clipBounds;
                // 隐藏节点只参与实例保留和层级排序，重新可见时再提交正文。
                jstring html = env->NewStringUTF(component.visible() ? component.html.c_str() : "");
                if (html == nullptr) break;
                jstring url = env->NewStringUTF(component.visible() ? component.url.c_str() : "");
                if (url == nullptr) {
                    env->DeleteLocalRef(html);
                    break;
                }
                env->CallVoidMethod(view, sync, static_cast<jlong>(component.viewId),
                                    bounds.x, bounds.y, bounds.width, bounds.height,
                                    clip.left(), clip.top(), clip.right(), clip.bottom(),
                                    html, component.nativeScrollY(), static_cast<jint>(component.background), url,
                                    static_cast<jint>(component.inputMode));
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
    }

    ~RendererBridge() {
        if (type_ != nullptr) env_->DeleteLocalRef(type_);
    }

    bool valid() const {
        return drawRect_ != nullptr && drawText_ != nullptr && drawLine_ != nullptr &&
               pushClip_ != nullptr && popClip_ != nullptr;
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
    JNIEnv*, jclass, jlong pointer, jlong viewId, jfloat height) {
    auto* value = host(pointer);
    return value != nullptr && value->application->setWebDocumentHeight(
        static_cast<svk::ViewId>(viewId), height) ? JNI_TRUE : JNI_FALSE;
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

extern "C" JNIEXPORT jint JNICALL
Java_com_svkapp_demo_NativeBridge_nativePrepareFrame(
    JNIEnv* env, jclass, jlong pointer, jdouble timeSeconds) {
    auto* value = host(pointer);
    if (value == nullptr) return 0;
    bool scrollOnly = false;
    const bool needsFrame = value->application->render(value->canvas, timeSeconds, &value->overlayCanvas, &scrollOnly);
    value->logRoute("render");
    value->syncWebComponents(env, scrollOnly);
    // 与 NativeBridge 的帧标志一致，Overlay 每帧独立提交。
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
