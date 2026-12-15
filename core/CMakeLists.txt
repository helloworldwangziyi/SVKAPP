add_library(svk_core STATIC
    src/application.cpp
    src/canvas.cpp
    src/drawer.cpp
    src/input.cpp
    src/pager.cpp
    src/pager_view.cpp
    src/scene.cpp
    src/scroll.cpp
    src/scroll_view.cpp
    src/view.cpp
    src/web_view.cpp
)

target_include_directories(svk_core PUBLIC include)
set_target_properties(svk_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
