cmake_minimum_required(VERSION 3.22)
project(SVKApp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_subdirectory(core)
add_subdirectory(app)

if(NOT ANDROID)
    enable_testing()
    add_subdirectory(tests)
endif()
