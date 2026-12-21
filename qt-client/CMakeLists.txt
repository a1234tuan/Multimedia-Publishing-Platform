cmake_minimum_required(VERSION 3.21)

project(MultimediaPublishingClient LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Network Multimedia)

add_executable(ruoyi-notice-probe src/notice_probe.cpp)
target_link_libraries(ruoyi-notice-probe PRIVATE Qt6::Widgets Qt6::Network)

set(DISPLAY_SOURCES
    src/display_window.cpp
    src/display_window.h
    src/publication_api.cpp
    src/publication_api.h
    src/video_panel.cpp
    src/video_panel.h
)
add_executable(multimedia-display WIN32 src/display_main.cpp ${DISPLAY_SOURCES})
set_target_properties(multimedia-display PROPERTIES AUTOMOC ON)
target_link_libraries(multimedia-display PRIVATE Qt6::Widgets Qt6::Network Qt6::Multimedia)

option(BUILD_TESTING "Build the Qt display regression tests" OFF)
if(BUILD_TESTING)
    enable_testing()
    find_package(Qt6 6.5 REQUIRED COMPONENTS Test)
    add_executable(display-priority-test tests/display_priority.cpp ${DISPLAY_SOURCES})
    set_target_properties(display-priority-test PROPERTIES AUTOMOC ON)
    target_include_directories(display-priority-test PRIVATE src)
    target_link_libraries(display-priority-test PRIVATE Qt6::Widgets Qt6::Network Qt6::Multimedia Qt6::Test)
    add_test(NAME display-priority COMMAND display-priority-test -platform offscreen)
    set_tests_properties(display-priority PROPERTIES TIMEOUT 30)
endif()
