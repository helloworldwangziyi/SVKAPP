cmake_minimum_required(VERSION 3.22)
project(svkapp_android LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

get_filename_component(SVKAPP_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../../../.." ABSOLUTE)
add_subdirectory("${SVKAPP_ROOT}/core" "${CMAKE_BINARY_DIR}/svk_core")
add_subdirectory("${SVKAPP_ROOT}/app" "${CMAKE_BINARY_DIR}/svk_app")

add_library(svkapp SHARED android_bridge.cpp)
target_include_directories(svkapp PRIVATE "${SVKAPP_ROOT}/app/include" "${SVKAPP_ROOT}/platform")
target_link_libraries(svkapp PRIVATE svk_app android log)
target_compile_options(svkapp PRIVATE -Wall -Wextra -Werror)
