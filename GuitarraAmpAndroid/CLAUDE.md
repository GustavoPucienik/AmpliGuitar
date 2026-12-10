# GuitarraAmp Android

Amplificador de guitarra para Android (Kotlin + Compose + C++/Oboe). O plano completo,
com as etapas e os critérios de aceite, está em `PLANO.md`. Trabalhar uma etapa por vez.

Estado: Etapas 1, 2 e 3 escritas e compilando; testes do motor (34) e Kotlin (7) passando.
Nada testado ainda no Redmi 14C (critérios de aceite no aparelho pendentes).

## Ambiente (Windows, Git Bash)

O Gradle 8.13 precisa de JDK 17–21: usar o JDK 21 portátil em `%LOCALAPPDATA%/Android/jdk21`
(o Java 25 do sistema não serve). SDK em `%LOCALAPPDATA%/Android/Sdk`, instalado pelo terminal
com `cmdline-tools/latest/bin/android.exe sdk install ...` (o sdkmanager virou "Android CLI").

```bash
export JAVA_HOME="$LOCALAPPDATA/Android/jdk21"
export ANDROID_HOME="$LOCALAPPDATA/Android/Sdk"
export PATH="$ANDROID_HOME/platform-tools:$PATH"
```

Instalados: platform-tools, platforms/android-36, build-tools 35 e 36, ndk/27.0.12077973, cmake/3.22.1.
Compilador C para os testes do motor no PC: llvm-mingw portátil em `%LOCALAPPDATA%/Android/llvm-mingw`.

## Comandos

```bash
./gradlew assembleDebug                                   # compilar
adb devices                                               # conferir o celular
adb install -r app/build/outputs/apk/debug/app-debug.apk  # instalar
adb shell am start -n app.guitarraamp/.MainActivity       # abrir
adb logcat -c && adb logcat -s GuitarraAmp:V AAudio:V oboe:V   # log do áudio
./gradlew installDebug                                    # compilar + instalar
./gradlew testDebugUnitTest                               # testes Kotlin (presets, JSON, notas)
motor-tests/run_tests.sh                                  # testes do motor.h no PC
motor-tests/run_tests.sh android                          # mesmos testes rodando no celular (adb)
```

## Regras

- `app/src/main/cpp/motor.h` é cópia do repositório do PC (GuitarraAmp2/codigo/motor.h).
  Não mudar a lógica de som aqui; se mudar, mudar nos dois.
- Callback de áudio (`Engine::onAudioReady`): nada de malloc/new, mutex, log, arquivo ou JNI.
  Parâmetros chegam por atomic/seqlock (`Engine::setPreset`).
- A ordem de `Preset.toFloatArray()` (Kotlin) tem que bater com `Engine::setPreset` (C++)
  e com o struct `Preset` do motor.h.
- Textos da interface em português.
