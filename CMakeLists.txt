cmake_minimum_required(VERSION 3.16)
project(Sonomix CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(GTK3 REQUIRED gtk+-3.0)
pkg_check_modules(PULSE REQUIRED libpulse-simple libpulse)
pkg_check_modules(X11 REQUIRED x11)

add_executable(Sonomix
    src/main.cpp
    src/audio_engine.cpp
    src/voice_dsp.cpp
    src/hotkeys.cpp
)

target_include_directories(Sonomix PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${GTK3_INCLUDE_DIRS}
    ${PULSE_INCLUDE_DIRS}
    ${X11_INCLUDE_DIRS}
    ${CMAKE_SOURCE_DIR}/third_party/miniaudio
)

target_link_libraries(Sonomix PRIVATE
    ${GTK3_LIBRARIES}
    ${PULSE_LIBRARIES}
    ${X11_LIBRARIES}
    pthread
    dl
    m
)
