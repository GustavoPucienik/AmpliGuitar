# GuitarraAmp Android

Versão Android do GuitarraAmp: transforma o celular num amplificador de guitarra.
Em desenvolvimento, uma etapa por vez (veja o [PLANO.md](PLANO.md)).

## Estado

- [x] Etapa 1: escolha de entrada e saída, medidores, latência, mudo
- [x] Etapa 2: motor completo e testes no computador (`motor-tests/`)
- [x] Etapa 3: abas Amp, Efeitos, Afinador e Metrônomo; 6 presets salvos
- [ ] Etapa 4: IR .wav e gravação em WAV
- [ ] Etapa 5: tocar com a tela apagada (serviço em segundo plano)

As etapas 1 a 3 estão escritas e com testes automáticos passando, mas ainda não foram testadas no aparelho.

Requer Android 8.0 ou mais novo. Aparelho de teste: Redmi 14C.

## Compilar

Precisa do Android SDK (com NDK e CMake) e de um JDK 17–21.

```bash
./gradlew assembleDebug
adb install -r app/build/outputs/apk/debug/app-debug.apk
```

Mais comandos (logcat, caminhos) no [CLAUDE.md](CLAUDE.md).

## Testes

```bash
./gradlew testDebugUnitTest        # Kotlin: presets, configurações, nomes das notas
motor-tests/run_tests.sh           # motor.h no computador
motor-tests/run_tests.sh android   # motor.h rodando no celular (desempenho real)
```

## Estrutura

| Caminho | O que é |
|---|---|
| `app/src/main/cpp/` | Áudio em C++: fluxos Oboe (`engine.cpp`), ponte JNI e o `motor.h` |
| `app/src/main/java/app/guitarraamp/audio/` | Ponte Kotlin ↔ C++ e lista de dispositivos de áudio |
| `app/src/main/java/app/guitarraamp/ui/` | Telas em Jetpack Compose |
| `app/src/main/java/app/guitarraamp/data/` | Presets e configurações salvas (DataStore) |
| `motor-tests/` | Testes do `motor.h` (afinador, NaN, metrônomo, IR, desempenho) |

O `motor.h` é uma cópia do da versão para PC: mudanças na lógica de som devem ir para os dois.
