cmake_minimum_required(VERSION 3.22.1)
project(guitarraamp LANGUAGES CXX)

find_package(oboe REQUIRED CONFIG)

add_library(guitarraamp SHARED
    engine.cpp
    jni_bridge.cpp
)

target_compile_options(guitarraamp PRIVATE -Wall -Wno-unused-function -O2)
target_link_libraries(guitarraamp PRIVATE oboe::oboe log android)
