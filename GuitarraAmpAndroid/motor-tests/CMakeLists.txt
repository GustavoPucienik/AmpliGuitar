# Testes do motor.h fora do app (no computador ou como executável Android).
# Uso: ver run_tests.sh
cmake_minimum_required(VERSION 3.18)
project(motor_tests C)

set(CMAKE_C_STANDARD 11)
add_executable(motor_tests motor_tests.c)
target_compile_options(motor_tests PRIVATE -O2 -Wall -Wno-unused-function)
if(NOT WIN32)
    target_link_libraries(motor_tests PRIVATE m)
endif()
if(ANDROID)
    # executável solto, rodado com adb shell
    set_target_properties(motor_tests PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()
