#!/usr/bin/env bash
# Roda os testes do motor.h.
#   ./run_tests.sh          no computador (llvm-mingw / clang / gcc)
#   ./run_tests.sh android  compila com o NDK, envia para o celular e roda lá (precisa de adb)
set -e
cd "$(dirname "$0")"
SDK="${ANDROID_HOME:-$LOCALAPPDATA/Android/Sdk}"
CMAKE_DIR=$(ls -d "$SDK"/cmake/*/bin 2>/dev/null | tail -1)
export PATH="$CMAKE_DIR:$LOCALAPPDATA/Android/llvm-mingw/bin:$PATH"

if [ "$1" = "android" ]; then
    NDK=$(ls -d "$SDK"/ndk/* | tail -1)
    cmake -S . -B build-android -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
        -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26 > /dev/null
    cmake --build build-android
    ADB="$SDK/platform-tools/adb"
    "$ADB" push build-android/motor_tests /data/local/tmp/motor_tests > /dev/null
    "$ADB" shell chmod 755 /data/local/tmp/motor_tests
    "$ADB" shell /data/local/tmp/motor_tests
else
    CC=${CC:-clang}
    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER="$CC" > /dev/null
    cmake --build build
    ./build/motor_tests
fi
