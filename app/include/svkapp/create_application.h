#pragma once

#include "svk/application.h"

#include <memory>

namespace svkapp {

// 双端唯一应用创建入口；平台只注入显示密度和按需帧请求，不在这里选择平台页面。
std::unique_ptr<svk::Application> createApplication(svk::AppConfig config);

} // namespace svkapp
