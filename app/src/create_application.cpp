#include "svkapp/create_application.h"

#include "home_scene.h"

#include <memory>
#include <utility>

namespace svkapp {

std::unique_ptr<svk::Application> createApplication(svk::AppConfig config) {
    const float density = config.density;
    auto application = std::make_unique<svk::Application>(std::move(config));
    application->setInitialScene(std::make_unique<HomeScene>(density));
    return application;
}

} // namespace svkapp
