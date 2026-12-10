# GuitarraAmp Android

Amplificador de guitarra para Android (Kotlin + Compose + C++/Oboe). O plano completo,
com as etapas e os critérios de aceite, está em `PLANO.md`. Trabalhar uma etapa por vez.

Estado: Etapa 1 escrita (entrada/saída, medidores, latência, mudo, ganho/volume),
ainda não testada no Redmi 14C.

## Ambiente (Windows, Git Bash)

O Gradle 8.13 precisa de JDK 17–21: usar o JBR do Android Studio, não o JDK 25 do sistema.

```bash
export JAVA_HOME="/c/Program Files/Android/Android Studio/jbr"
export ANDROID_HOME="$LOCALAPPDATA/Android/Sdk"
export PATH="$ANDROID_HOME/platform-tools:$PATH"
```

O NDK e o CMake são baixados pelo Gradle na primeira compilação (com as licenças do SDK aceitas).

## Comandos

```bash
./gradlew assembleDebug                                   # compilar
adb devices                                               # conferir o celular
adb install -r app/build/outputs/apk/debug/app-debug.apk  # instalar
adb shell am start -n app.guitarraamp/.MainActivity       # abrir
adb logcat -c && adb logcat -s GuitarraAmp:V AAudio:V oboe:V   # log do áudio
./gradlew installDebug                                    # compilar + instalar
```

## Regras

- `app/src/main/cpp/motor.h` é cópia do repositório do PC (GuitarraAmp2/codigo/motor.h).
  Não mudar a lógica de som aqui; se mudar, mudar nos dois.
- Callback de áudio (`Engine::onAudioReady`): nada de malloc/new, mutex, log, arquivo ou JNI.
  Parâmetros chegam por atomic/seqlock (`Engine::setPreset`).
- A ordem de `Preset.toFloatArray()` (Kotlin) tem que bater com `Engine::setPreset` (C++)
  e com o struct `Preset` do motor.h.
- Textos da interface em português.
