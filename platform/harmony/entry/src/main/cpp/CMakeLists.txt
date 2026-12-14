cmake_minimum_required(VERSION 3.22)
project(svkapp_harmony LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

get_filename_component(SVKAPP_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../../../.." ABSOLUTE)
add_subdirectory("${SVKAPP_ROOT}/core" "${CMAKE_BINARY_DIR}/svk_core")
add_subdirectory("${SVKAPP_ROOT}/app" "${CMAKE_BINARY_DIR}/svk_app")

add_library(svkapp SHARED native_entry.cpp)
target_include_directories(svkapp PRIVATE "${SVKAPP_ROOT}/app/include" "${SVKAPP_ROOT}/platform")
target_link_libraries(svkapp PUBLIC svk_app libace_napi.z.so libhilog_ndk.z.so)
target_compile_options(svkapp PRIVATE -Wall -Wextra -Werror -Wno-unused-command-line-argument)
