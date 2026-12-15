cmake_minimum_required(VERSION 3.21)

project(MultimediaPublishingClient LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Network Multimedia)

add_executable(ruoyi-notice-probe src/notice_probe.cpp)
target_link_libraries(ruoyi-notice-probe PRIVATE Qt6::Widgets Qt6::Network)

add_executable(multimedia-display WIN32
    src/display_main.cpp
    src/display_window.cpp
    src/display_window.h
    src/publication_api.cpp
    src/publication_api.h
    src/video_panel.cpp
    src/video_panel.h
)
set_target_properties(multimedia-display PROPERTIES AUTOMOC ON)
target_link_libraries(multimedia-display PRIVATE Qt6::Widgets Qt6::Network Qt6::Multimedia)
