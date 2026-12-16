#include "napi/native_api.h"
#include "hilog/log.h"

#include "svkapp/create_application.h"
#include "web_input.h"

#include <cmath>
#include <initializer_list>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr uint32_t kLogDomain = 0x534B;
constexpr const char* kLogTag = "SVKApp";

double number(napi_env env, napi_value value);
napi_value numberValue(napi_env env, double value);
napi_value boolValue(napi_env env, bool value);

struct NapiHost {
    napi_env env = nullptr;
    napi_ref frameHost = nullptr;
    std::unique_ptr<svk::Application> application;
    svk::Canvas canvas;
    svk::Canvas overlayCanvas;
    uint64_t loggedRoute = 0;
    bool destroyed = false;

    NapiHost(napi_env environment, napi_value hostObject, float density) : env(environment) {
        napi_create_reference(env, hostObject, 1, &frameHost);
        svk::AppConfig config;
        config.density = density;
        config.measureText = [this](const std::string& text, float textSize, bool bold) {
            return measureText(text, textSize, bold);
        };
        config.requestFrame = [this] { requestFrame(); };
        application = svkapp::createApplication(std::move(config));
        logRoute("create");
    }

    ~NapiHost() {
        shutdown();
    }

    void shutdown() {
        if (destroyed) return;
        destroyed = true;
        application.reset();
        if (env != nullptr && frameHost != nullptr) {
            napi_delete_reference(env, frameHost);
            frameHost = nullptr;
        }
        OH_LOG_Print(LOG_APP, LOG_INFO, kLogDomain, kLogTag, "application destroyed");
    }

    float measureText(const std::string& text, float textSize, bool bold) {
        if (destroyed || env == nullptr || frameHost == nullptr) return NAN;
        napi_value host = nullptr;
        napi_value callback = nullptr;
        napi_value result = nullptr;
        napi_get_reference_value(env, frameHost, &host);
        napi_get_named_property(env, host, "measureText", &callback);
        napi_value value = nullptr;
        napi_create_string_utf8(env, text.c_str(), NAPI_AUTO_LENGTH, &value);
        napi_value args[] = {value, numberValue(env, textSize), boolValue(env, bold)};
        const napi_status status = napi_call_function(env, host, callback, 3, args, &result);
        return status == napi_ok ? static_cast<float>(number(env, result)) : NAN;
    }

    void requestFrame() {
        if (destroyed || env == nullptr || frameHost == nullptr) return;
        napi_value host = nullptr;
        napi_value callback = nullptr;
        napi_value result = nullptr;
        napi_get_reference_value(env, frameHost, &host);
        napi_get_named_property(env, host, "requestFrame", &callback);
        const napi_status status = napi_call_function(env, host, callback, 0, nullptr, &result);
        if (status != napi_ok) {
            OH_LOG_Print(LOG_APP, LOG_ERROR, kLogDomain, kLogTag,
                         "requestFrame failed: %{public}d", static_cast<int>(status));
        }
    }

    void logRoute(const char* reason) {
        if (application == nullptr || application->activeScene() == nullptr) return;
        const uint64_t route = application->currentRouteId();
        if (route == loggedRoute) return;
        loggedRoute = route;
        OH_LOG_Print(LOG_APP, LOG_INFO, kLogDomain, kLogTag,
                     "route_id=%{public}llu scene=%{public}s reason=%{public}s",
                     static_cast<unsigned long long>(route), application->activeScene()->name().c_str(), reason);
    }

    void syncWebComponents() {
        if (destroyed || env == nullptr || frameHost == nullptr || application == nullptr) return;
        napi_value host = nullptr;
        napi_value callback = nullptr;
        napi_value result = nullptr;
        napi_get_reference_value(env, frameHost, &host);
        const auto& components = application->webComponents();
        napi_value states = nullptr;
        napi_create_array_with_length(env, components.size(), &states);
        for (size_t index = 0; index < components.size(); ++index) {
            const auto& component = components[index];
            const auto bounds = component.renderBounds();
            const auto& clip = component.clipBounds;
            napi_value state = nullptr;
            napi_create_object(env, &state);
            napi_set_named_property(env, state, "routeId", numberValue(env, component.routeId));
            napi_set_named_property(env, state, "viewId", numberValue(env, component.viewId));
            napi_set_named_property(env, state, "left", numberValue(env, bounds.x));
            napi_set_named_property(env, state, "top", numberValue(env, bounds.y));
            napi_set_named_property(env, state, "width", numberValue(env, bounds.width));
            napi_set_named_property(env, state, "height", numberValue(env, bounds.height));
            napi_set_named_property(env, state, "clipLeft", numberValue(env, clip.left()));
            napi_set_named_property(env, state, "clipTop", numberValue(env, clip.top()));
            napi_set_named_property(env, state, "clipRight", numberValue(env, clip.right()));
            napi_set_named_property(env, state, "clipBottom", numberValue(env, clip.bottom()));
            napi_set_named_property(env, state, "visible", boolValue(env, component.visible()));
            napi_set_named_property(env, state, "fitContent", boolValue(env, component.usesDocumentTranslation()));
            napi_set_named_property(env, state, "scrollY", numberValue(env, component.nativeScrollY()));
            napi_set_named_property(env, state, "background", numberValue(env, component.background));
            napi_set_named_property(env, state, "inputMode", numberValue(env, static_cast<int>(component.inputMode)));
            napi_set_named_property(env, state, "inputEnabled", boolValue(env, component.inputEnabled));
            napi_set_named_property(env, state, "preload", boolValue(env, component.preload));
            napi_set_named_property(env, state, "transitionPreload", boolValue(env, component.transitionPreload));
            napi_value html = nullptr;
            napi_create_string_utf8(env, component.html.c_str(), NAPI_AUTO_LENGTH, &html);
            napi_set_named_property(env, state, "html", html);
            napi_value url = nullptr;
            napi_create_string_utf8(env, component.url.c_str(), NAPI_AUTO_LENGTH, &url);
            napi_set_named_property(env, state, "url", url);
            napi_set_element(env, states, static_cast<uint32_t>(index), state);
        }

        napi_get_named_property(env, host, "syncWebViews", &callback);
        napi_value args[] = {states};
        const napi_status status = napi_call_function(env, host, callback, 1, args, &result);
        if (status != napi_ok) {
            OH_LOG_Print(LOG_APP, LOG_ERROR, kLogDomain, kLogTag,
                         "syncWebViews failed: %{public}d", static_cast<int>(status));
        }
    }
};

NapiHost* getHost(napi_env env, napi_value value) {
    void* data = nullptr;
    if (napi_get_value_external(env, value, &data) != napi_ok) return nullptr;
    return static_cast<NapiHost*>(data);
}

double number(napi_env env, napi_value value) {
    double result = 0.0;
    napi_get_value_double(env, value, &result);
    return result;
}

int32_t integer(napi_env env, napi_value value) {
    int32_t result = 0;
    napi_get_value_int32(env, value, &result);
    return result;
}

napi_value numberValue(napi_env env, double value) {
    napi_value result = nullptr;
    napi_create_double(env, value, &result);
    return result;
}

napi_value uintValue(napi_env env, uint32_t value) {
    napi_value result = nullptr;
    napi_create_uint32(env, value, &result);
    return result;
}

napi_value boolValue(napi_env env, bool value) {
    napi_value result = nullptr;
    napi_get_boolean(env, value, &result);
    return result;
}

class RendererBridge {
public:
    RendererBridge(napi_env env, napi_value renderer) : env_(env), renderer_(renderer) {}

    void operator()(const svk::DrawRect& command) {
        call("drawRect", {
            numberValue(env_, command.bounds.left()), numberValue(env_, command.bounds.top()),
            numberValue(env_, command.bounds.right()), numberValue(env_, command.bounds.bottom()),
            uintValue(env_, command.color.value), numberValue(env_, command.cornerRadius)});
    }

    void operator()(const svk::DrawText& command) {
        napi_value text = nullptr;
        napi_create_string_utf8(env_, command.text.c_str(), NAPI_AUTO_LENGTH, &text);
        call("drawText", {
            numberValue(env_, command.bounds.left()), numberValue(env_, command.bounds.top()),
            numberValue(env_, command.bounds.right()), numberValue(env_, command.bounds.bottom()), text,
            uintValue(env_, command.color.value), numberValue(env_, command.textSize),
            uintValue(env_, static_cast<uint32_t>(command.align)), boolValue(env_, command.bold)});
    }

    void operator()(const svk::DrawLine& command) {
        call("drawLine", {
            numberValue(env_, command.from.x), numberValue(env_, command.from.y),
            numberValue(env_, command.to.x), numberValue(env_, command.to.y),
            uintValue(env_, command.color.value), numberValue(env_, command.strokeWidth)});
    }

    void operator()(const svk::PushClip& command) {
        call("pushClip", {
            numberValue(env_, command.bounds.left()), numberValue(env_, command.bounds.top()),
            numberValue(env_, command.bounds.right()), numberValue(env_, command.bounds.bottom())});
    }

    void operator()(const svk::PopClip&) {
        call("popClip", {});
    }

    void operator()(const svk::PushTranslation& command) {
        call("pushTranslation", {numberValue(env_, command.x), numberValue(env_, command.y)});
    }

    void operator()(const svk::PopTranslation&) {
        call("popTranslation", {});
    }

private:
    void call(const char* name, std::initializer_list<napi_value> args) {
        napi_value method = nullptr;
        napi_value result = nullptr;
        napi_get_named_property(env_, renderer_, name, &method);
        const napi_status status = napi_call_function(
            env_, renderer_, method, args.size(), args.begin(), &result);
        if (status != napi_ok) {
            OH_LOG_Print(LOG_APP, LOG_ERROR, kLogDomain, kLogTag,
                         "renderer call failed: %{public}s status=%{public}d", name, static_cast<int>(status));
        }
    }

    napi_env env_;
    napi_value renderer_;
};

napi_value Create(napi_env env, napi_callback_info info) {
    size_t argc = 2;
    napi_value args[2] = {};
    napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
    if (argc != 2) return nullptr;
    auto* host = new NapiHost(env, args[0], static_cast<float>(number(env, args[1])));
    napi_value external = nullptr;
    const napi_status status = napi_create_external(
        env, host, [](napi_env, void* data, void*) { delete static_cast<NapiHost*>(data); }, nullptr, &external);
    if (status != napi_ok) {
        delete host;
        return nullptr;
    }
    return external;
}

napi_value Destroy(napi_env env, napi_callback_info info) {
    size_t argc = 1;
    napi_value args[1] = {};
    napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
    if (auto* host = getHost(env, args[0])) host->shutdown();
    return nullptr;
}

napi_value SetViewport(napi_env env, napi_callback_info info) {
    size_t argc = 7;
    napi_value args[7] = {};
    napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
    if (argc != 7) return nullptr;
    if (auto* host = getHost(env, args[0])) {
        const float width = static_cast<float>(number(env, args[1]));
        const float height = static_cast<float>(number(env, args[2]));
        host->application->setViewport(width, height, svk::Insets{
            static_cast<float>(number(env, args[3])), static_cast<float>(number(env, args[4])),
            static_cast<float>(number(env, args[5])), static_cast<float>(number(env, args[6]))});
        OH_LOG_Print(LOG_APP, LOG_INFO, kLogDomain, kLogTag,
                     "viewport=%{public}dx%{public}d", static_cast<int>(width), static_cast<int>(height));
    }
    return nullptr;
}

napi_value Touch(napi_env env, napi_callback_info info) {
    size_t argc = 7;
    napi_value args[7] = {};
    napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
    if (argc != 6 && argc != 7) return boolValue(env, false);
    auto* host = getHost(env, args[0]);
    if (host == nullptr || host->destroyed) return boolValue(env, false);
    const int32_t action = integer(env, args[1]);
    const svk::PointerAction pointerAction = action == 0 ? svk::PointerAction::Down
        : action == 1 ? svk::PointerAction::Move
        : action == 2 ? svk::PointerAction::Up : svk::PointerAction::Cancel;
    const svk::PointerEvent event{pointerAction, integer(env, args[2]),
        svk::Point{static_cast<float>(number(env, args[3])), static_cast<float>(number(env, args[4]))},
        number(env, args[5])};
    if (argc == 7) {
        const auto hit = static_cast<svk::WebHit>(integer(env, args[6]));
        return numberValue(env, static_cast<int>(host->application->dispatchWebPointer(event, hit)));
    }
    const bool handled = host->application->dispatchPointer(event);
    host->logRoute("touch");
    return boolValue(env, handled);
}

napi_value SetWebDocumentHeight(napi_env env, napi_callback_info info) {
    size_t argc = 4;
    napi_value args[4] = {};
    napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
    if (argc != 4) return boolValue(env, false);
    auto* host = getHost(env, args[0]);
    if (host == nullptr || host->destroyed) return boolValue(env, false);
    return boolValue(env, host->application->setWebDocumentHeight(
        static_cast<svk::RouteId>(number(env, args[1])),
        static_cast<svk::ViewId>(number(env, args[2])),
        static_cast<float>(number(env, args[3]))));
}

napi_value HandleBack(napi_env env, napi_callback_info info) {
    size_t argc = 1;
    napi_value args[1] = {};
    napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
    auto* host = getHost(env, args[0]);
    if (host == nullptr) return boolValue(env, false);
    const bool handled = host->application->handleBack();
    host->logRoute("back");
    return boolValue(env, handled);
}

napi_value WebViewsPrepared(napi_env env, napi_callback_info info) {
    size_t argc = 2;
    napi_value args[2] = {};
    napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
    if (argc != 2) return boolValue(env, false);
    auto* host = getHost(env, args[0]);
    if (host == nullptr || host->destroyed) return boolValue(env, false);
    return boolValue(env, host->application->notifyPlatformPrepared(
        static_cast<svk::RouteId>(number(env, args[1]))));
}

napi_value Render(napi_env env, napi_callback_info info) {
    size_t argc = 4;
    napi_value args[4] = {};
    napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
    if (argc != 4) return boolValue(env, false);
    auto* host = getHost(env, args[0]);
    if (host == nullptr || host->destroyed) return boolValue(env, false);
    const bool needsFrame = host->application->render(host->canvas, number(env, args[3]), &host->overlayCanvas);
    RendererBridge bridge(env, args[1]);
    for (const auto& command : host->canvas.commands()) std::visit(bridge, command);
    RendererBridge overlayBridge(env, args[2]);
    for (const auto& command : host->overlayCanvas.commands()) std::visit(overlayBridge, command);
    host->syncWebComponents();
    host->logRoute("render");
    return boolValue(env, needsFrame);
}

napi_value OnPause(napi_env env, napi_callback_info info) {
    size_t argc = 1;
    napi_value args[1] = {};
    napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
    if (auto* host = getHost(env, args[0])) {
        host->application->onPause();
        OH_LOG_Print(LOG_APP, LOG_INFO, kLogDomain, kLogTag, "application paused");
    }
    return nullptr;
}

napi_value OnResume(napi_env env, napi_callback_info info) {
    size_t argc = 1;
    napi_value args[1] = {};
    napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
    if (auto* host = getHost(env, args[0])) {
        host->application->onResume();
        OH_LOG_Print(LOG_APP, LOG_INFO, kLogDomain, kLogTag, "application resumed");
    }
    return nullptr;
}

napi_value Init(napi_env env, napi_value exports) {
    const napi_property_descriptor descriptors[] = {
        {"create", nullptr, Create, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"destroy", nullptr, Destroy, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"setViewport", nullptr, SetViewport, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"touch", nullptr, Touch, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"webTouch", nullptr, Touch, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"setWebDocumentHeight", nullptr, SetWebDocumentHeight, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"webViewsPrepared", nullptr, WebViewsPrepared, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"handleBack", nullptr, HandleBack, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"render", nullptr, Render, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"onPause", nullptr, OnPause, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"onResume", nullptr, OnResume, nullptr, nullptr, nullptr, napi_default, nullptr},
    };
    napi_define_properties(env, exports, sizeof(descriptors) / sizeof(descriptors[0]), descriptors);
    napi_value script = nullptr;
    napi_create_string_utf8(env, svk::platform::kWebInputScript, NAPI_AUTO_LENGTH, &script);
    napi_set_named_property(env, exports, "webInputScript", script);
    return exports;
}

napi_module gModule = {
    .nm_version = 1,
    .nm_flags = 0,
    .nm_filename = nullptr,
    .nm_register_func = Init,
    .nm_modname = "svkapp",
    .nm_priv = nullptr,
    .reserved = {0},
};

} // namespace

extern "C" __attribute__((constructor)) void RegisterSVKAppModule() {
    napi_module_register(&gModule);
}
