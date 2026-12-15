add_library(svk_app STATIC
    src/app_top_bar.cpp
    src/create_application.cpp
    src/home_scene.cpp
    src/detail_scene.cpp
    src/linked_scene.cpp
    src/dual_web_scene.cpp
)

target_include_directories(svk_app PUBLIC include)
target_link_libraries(svk_app PUBLIC svk_core)
set_target_properties(svk_app PROPERTIES POSITION_INDEPENDENT_CODE ON)
