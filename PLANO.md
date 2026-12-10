# Plano: GuitarraAmp para Android (Kotlin + C++)

10 de dez. de 2026 · @Gustavo

## Objetivo e escopo

O app transforma o celular Android num amplificador de guitarra: a guitarra entra pelo microfone (splitter P2) ou por uma interface USB-C, passa pelos efeitos e sai na saída que o usuário escolher (fone com fio, alto-falante ou Bluetooth). É a versão Android do GuitarraAmp 2 do Windows e reaproveita o mesmo motor de som em C (`motor.h`).

Entra na versão 1:

- Escolha manual de entrada e saída de áudio, inclusive forçar o alto-falante com algo plugado na P2.
- Motor completo: ganho, noise gate, distorção, equalizador de 3 bandas, caixa (interna ou IR .wav), eco, reverb e volume.
- Afinador com ponteiro, medidores de entrada e saída e aviso de clip.
- Metrônomo (BPM, compasso, volume) e gravação em WAV.
- 6 presets salvos, com os mesmos presets de fábrica do Windows: Limpo, Limpo Strato (pos. 4), Crunch, Rock, Metal e Solo.
- Continuar tocando com a tela apagada ou o app em segundo plano.

Fica fora da versão 1: iPhone, tocar junto com MP3, looper e modelos NAM.

App alvo: Redmi 14C, mas deve funcionar em qualquer Android 8.0 ou mais novo.

## Ambiente de desenvolvimento

O Android Studio não é obrigatório, porque o Claude Code compila pelo terminal com `./gradlew`. Mesmo assim, ele é o jeito mais fácil de instalar o SDK, o NDK e o CMake, e o editor de layout ajuda a ver as telas em Compose. Recomendação: instalar o Android Studio e usar o Claude Code no terminal para escrever, compilar e testar.

| Componente | Para quê | Onde instalar |
|---|---|---|
| JDK 17 | Rodar o Gradle | Já vem com o Android Studio |
| Android SDK Platform (API mais recente) | Compilar o app | SDK Manager do Android Studio |
| Android SDK Platform-Tools (adb) | Instalar no celular e ler o logcat | SDK Manager |
| NDK (versão mais recente estável) | Compilar o C/C++ | SDK Manager > SDK Tools |
| CMake | Montar a parte nativa | SDK Manager > SDK Tools |

Sem o Android Studio, os mesmos itens podem ser instalados com o `sdkmanager` (Command-line Tools).

Preparar o Redmi para receber o app:

1. Configurações > Sobre o telefone: tocar 7 vezes em "Versão do HyperOS" (ou "Versão da MIUI") para liberar as opções do desenvolvedor.
2. Configurações adicionais > Opções do desenvolvedor: ligar Depuração USB e Instalar via USB. Na Xiaomi, esta segunda opção costuma pedir login na conta Mi.
3. Ligar o celular no cabo, aceitar a chave do computador e conferir com `adb devices`.

## Hardware de teste

O adaptador P10 → P2 simples não funciona: ele liga a guitarra no contato do fone esquerdo, que é saída de som. O app precisa de uma destas duas ligações, e a primeira etapa existe para confirmar qual delas o Redmi aceita.

| Ligação | Preço aprox. | Saída para ouvir | Observação |
|---|---|---|---|
| Splitter P2 fone + microfone (TRRS) + adaptador P10 → P2 | R$15 | Fone com fio na saída verde do splitter | A guitarra vai na saída rosa (microfone). Pode ter chiado |
| Cabo ou interface USB-C com chip conversor | R$50–100 | Fone com fio na P2 do celular, ou a saída da própria interface | Menos ruído e P2 livre. Precisa ser reconhecida como áudio USB |

Para os testes também são necessários um fone com fio (a referência de latência) e, se possível, um fone Bluetooth, para conferir a escolha de saída.

## Arquitetura

O `motor.h` é o mesmo arquivo do Windows; tudo que é novo no Android fica em volta dele.

```
GuitarraAmpAndroid/
├── PLANO.md                  este documento
├── CLAUDE.md                 comandos de compilar, instalar e logcat
├── settings.gradle.kts
├── build.gradle.kts
└── app/
    ├── build.gradle.kts      Compose, Oboe (Prefab), kotlinx.serialization, DataStore
    └── src/
        ├── main/
        │   ├── AndroidManifest.xml
        │   ├── cpp/
        │   │   ├── CMakeLists.txt
        │   │   ├── motor.h           copiado do Windows, sem mudar a lógica
        │   │   ├── engine.cpp / .h   fluxos Oboe + chamada do motor
        │   │   ├── wav_io.cpp / .h   ler IR e gravar WAV
        │   │   └── jni_bridge.cpp    funções chamadas pelo Kotlin
        │   └── java/.../guitarraamp/
        │       ├── MainActivity.kt
        │       ├── audio/AudioEngine.kt, AudioService.kt, DeviceRepository.kt
        │       ├── data/Preset.kt, PresetRepository.kt
        │       └── ui/  TocarScreen, AmpScreen, EfeitosScreen, AfinadorScreen, MetronomoScreen, tema
        └── test/                 testes Kotlin
    └── motor-tests/              alvo CMake que testa o motor.h no computador
```

## Áudio nativo (C++ com Oboe)

Todo o som roda em C++ com a biblioteca Oboe do Google, num fluxo full-duplex: entrada e saída abertas juntas, com o `motor_bloco()` do `motor.h` chamado a cada bloco. O Kotlin nunca toca nas amostras.

Configuração dos fluxos:

- Usar a dependência Maven `com.google.oboe:oboe` (Prefab), na versão estável mais recente, e a classe `oboe::FullDuplexStream` (ou a do exemplo LiveEffect da Oboe).
- `PerformanceMode::LowLatency` e `SharingMode::Exclusive`. Se o exclusivo falhar, a Oboe cai para o compartilhado sozinha.
- Formato float, taxa 48000 Hz (o `motor.h` usa `TAXA = 48000` fixo) com `setSampleRateConversionQuality(Medium)` para dispositivos com outra taxa.
- Entrada com `InputPreset::Unprocessed`, que desliga o cancelamento de ruído e o controle automático de ganho do microfone, que estragam o som da guitarra. Se o aparelho não aceitar, usar `VoiceRecognition`.
- Entrada com o número de canais nativo do dispositivo; o motor já escolhe o canal com mais sinal. Saída em estéreo.
- Buffer de saída em 2× framesPerBurst, com um ajuste "Latência baixa / Estável" na tela para dobrar o buffer se picotar.

Escolha de dispositivos:

- O Kotlin lista entradas e saídas com `AudioManager.getDevices()` e passa o id do `AudioDeviceInfo` para o C++, que usa `setDeviceId()`. É isso que permite forçar o alto-falante ou o Bluetooth com o splitter plugado.
- Um `AudioDeviceCallback` no Kotlin avisa quando algo é plugado ou removido. A lista se atualiza e, se o dispositivo em uso sumiu, o fluxo é reaberto no padrão.
- Erro `ErrorDisconnected` no `onErrorAfterClose` da Oboe também reabre o fluxo.

Regras do callback de áudio (quebrar qualquer uma causa estalos):

- Nada de malloc/new, mutex, log, acesso a arquivo ou chamada JNI dentro do callback.
- Parâmetros vindos do Kotlin são gravados em variáveis simples ou `std::atomic` e lidos no início do bloco (o `motor_bloco` já copia o preset).
- Gravação: o callback só escreve na fila do motor (`grav`); uma thread C++ separada esvazia a fila e grava o WAV.

O `motor.h` no Android: incluir direto no `engine.cpp`, porque ele já é C compatível com C++. Se o compilador reclamar, criar um `motor.c` com uma pequena API C. O `SEM_DENORMAIS()` só vale em x86, mas em ARM64 o flush-to-zero deve ser ligado no registrador FPCR, no começo do callback: é obrigatório, senão o reverb fica dezenas de vezes mais lento.

## API entre Kotlin e C++ (JNI)

A ponte fica num objeto Kotlin `AudioEngine` com funções `external`, implementadas em `jni_bridge.cpp`. A API é pequena de propósito: o Kotlin envia parâmetros e lê estados, e o C++ cuida do resto.

| Função Kotlin | O que faz | Chamada por |
|---|---|---|
| `create()` / `destroy()` | Cria e libera o motor | AudioService |
| `start(inputId: Int, outputId: Int, lowLatency: Boolean): Int` | Abre o full-duplex; 0 = padrão do sistema; devolve código de erro | Tela Tocar |
| `stop()` | Fecha os fluxos | Tela Tocar, serviço |
| `setPreset(values: FloatArray)` | Envia todos os parâmetros do preset de uma vez, na ordem do struct Preset | ViewModel |
| `setMute(on: Boolean)` | Mudo suave | Tela Tocar |
| `getMeters(): FloatArray` | [picoEntrada, picoSaida, clip], zera os picos | UI, ~30 vezes/s |
| `getFrequency(): Float` | Frequência do afinador (`motor_frequencia`); 0 = sem nota | Afinador, ~20 vezes/s, fora da thread principal |
| `setMetronome(on: Boolean, bpm: Float, beats: Int, volume: Float)` | Liga e ajusta o metrônomo | Tela Metrônomo |
| `getBeat(): Int` | Batida atual, para as luzes | Tela Metrônomo |
| `loadIr(samples: FloatArray, name: String)` | Troca o IR com segurança (`ir_novo` / `ir_velho`) | Tela Amp |
| `clearIr()` | Volta para a caixa interna | Tela Amp |
| `startRecording(fd: Int)` / `stopRecording()` | Grava WAV num descritor de arquivo aberto pelo Kotlin | Tela Gravar |
| `getLatencyMs(): Float` | Latência estimada (entrada + saída) | Tela Tocar |

Detalhes:

- IR: o Kotlin abre o arquivo pelo seletor do Android e lê os bytes; um leitor de WAV em C++ (PCM 16/24/32 bits e float) converte para mono 48 kHz e chama `ir_criar()`. O arquivo escolhido é copiado para a pasta interna do app, para voltar a carregar na próxima abertura.
- Gravação: o Kotlin cria o arquivo em Música/GuitarraAmp pelo MediaStore e passa o descritor (`ParcelFileDescriptor.detachFd()`); o C++ escreve o WAV, igual ao `gravador_*` do Windows, e fecha o descritor ao parar.

## Telas (Jetpack Compose)

Cinco abas numa barra inferior, com tema escuro e laranja como cor de destaque, iguais ao app do Windows. Controles com no mínimo 48 dp de altura, para usar com o dedo enquanto segura a guitarra.

| Aba | Conteúdo |
|---|---|
| Tocar | Liga/desliga o áudio, escolha de entrada e saída, medidores com aviso de clip, latência, botão grande de mudo, os 6 presets |
| Amp | Ganho, noise gate (liga + limiar), distorção (liga + quantidade), graves, médios, agudos, caixa (liga, carregar IR, caixa interna), volume |
| Efeitos | Eco (liga, tempo, mistura) e reverb (liga, tamanho, mistura) |
| Afinador | Ponteiro de ±50 cents desenhado em Canvas, nota em português, cents, Hz e dica "suba / desça" |
| Metrônomo e gravação | BPM (30–240), compasso 2/3/4/6, volume, luzes das batidas; gravar/parar, tempo gravado e lista das gravações |

Comportamento:

- Um `MainViewModel` guarda o estado da UI em `StateFlow` e chama o `AudioEngine`. Mudar um slider envia `setPreset()` na hora, sem esperar salvar.
- Presets: "Salvar", "Renomear", "Desfazer mudanças" e "Restaurar fábrica", como no Windows. Salvos em JSON com kotlinx.serialization no DataStore, junto com a última entrada e saída e o último preset usado.
- Tela sempre ligada enquanto o áudio estiver ativo (`FLAG_KEEP_SCREEN_ON`).
- Funciona em retrato e paisagem; em paisagem, Amp e Efeitos ficam lado a lado.

## Manifest, permissões e segundo plano

minSdk 26 (Android 8.0, onde o AAudio começa) e targetSdk na API mais recente. Linguagem Kotlin, Compose, CMake para a parte nativa e ABIs arm64-v8a (o Redmi) e x86_64 (emulador).

| Permissão | Por quê | Quando pedir |
|---|---|---|
| `RECORD_AUDIO` | Ler a guitarra pela entrada | Ao tocar em "Ligar" pela primeira vez, com uma tela explicando o motivo |
| `FOREGROUND_SERVICE` e `FOREGROUND_SERVICE_MICROPHONE` | Continuar tocando com a tela apagada | Declarar no manifest; não tem aviso |
| `POST_NOTIFICATIONS` (Android 13+) | Mostrar a notificação "Tocando" com o botão Parar | Junto com o microfone |
| `MODIFY_AUDIO_SETTINGS` | Ajustes de roteamento de áudio | Declarar no manifest |

Segundo plano: o áudio vive num `AudioService` (serviço em primeiro plano do tipo microphone), com notificação fixa e botões Mudo e Parar. A partir do Android 14, um serviço de microfone só pode ser iniciado com o app visível; por isso o serviço sobe quando o usuário toca em "Ligar".

Xiaomi/HyperOS: o sistema costuma fechar apps em segundo plano. A tela de ajuda deve explicar como colocar o GuitarraAmp em "Sem restrições" na economia de bateria.

## Etapas

Se a guitarra não aparecer no medidor na etapa 1, troca-se a ligação antes de escrever qualquer outra parte. Cada etapa só termina quando os critérios abaixo passam no Redmi.

Critérios de aceite:

- [ ] Etapa 1: o medidor de entrada reage à guitarra; o som sai no fone com fio; a saída troca para alto-falante e Bluetooth sem fechar o app; a latência aparece na tela.
- [ ] Etapa 2: os testes do motor passam no computador; distorção, EQ, caixa, eco e reverb soam no celular sem picotes por 10 minutos.
- [ ] Etapa 3: as 5 abas funcionam; presets salvos continuam lá depois de fechar e abrir o app; o afinador acerta as 6 cordas soltas.
- [ ] Etapa 4: um IR .wav baixado da internet carrega e muda o som; o metrônomo fica no tempo; a gravação abre em outro player.
- [ ] Etapa 5: o som continua por 5 minutos com a tela apagada; tirar e recolocar o fone não trava o app; o botão Parar da notificação funciona.

## Testes e riscos

Testes automáticos:

- Motor no computador: um alvo CMake separado compila o `motor.h` para o PC e roda os mesmos testes da versão Windows: afinador acertando as 6 cordas soltas com sinal simulado, nenhuma saída NaN/infinita com todos os efeitos ligados, metrônomo no tempo certo, troca de IR e WAV válido. Também mede o tempo: 1 s de áudio tem que ser processado bem abaixo de 1 s.
- Leitor de WAV do IR: arquivos de 16, 24 e 32 bits e float, mono e estéreo, 44,1 e 48 kHz.
- Kotlin: testes de unidade para salvar e carregar presets e para a conversão Preset ↔ FloatArray.

Teste manual no Redmi (a cada etapa): ligar a guitarra, ver o medidor reagir, ouvir no fone com fio, trocar a saída para alto-falante e Bluetooth, tirar e recolocar o fone com o áudio ligado, apagar a tela por 5 minutos e conferir que continua tocando.

| Risco | Efeito | Plano B |
|---|---|---|
| O Redmi não reconhece a guitarra pelo splitter (resistência baixa demais para "microfone") | Sem entrada pela P2 | Interface USB-C com chip |
| Interface USB-C não reconhecida como áudio USB | Sem entrada pelo USB-C | Trocar por um modelo anunciado como compatível com Android/OTG |
| Latência alta no Redmi (sem caminho rápido do AAudio) | Atraso acima de ~60 ms com fone com fio | Opção de buffer menor e IR mais curto; aceitar como limite do aparelho |
| `InputPreset::Unprocessed` não suportado | Som abafado ou com volume oscilando | Cair para `VoiceRecognition` |
| HyperOS fecha o app em segundo plano | Som para com a tela apagada | Serviço em primeiro plano + instrução de bateria "Sem restrições" |
| Bluetooth | 150–300 ms de atraso | Avisar na tela; não tem solução no app |
| CPU fraca com IR longo + reverb | Picotes | Limitar IR a 2048 amostras (já é o `IR_MAX`) e flush-to-zero ligado |

## Como passar para o Claude Code

1. Criar a pasta do projeto, por exemplo GuitarraAmpAndroid.
2. Exportar este documento em Markdown e salvar na pasta como PLANO.md.
3. Copiar `motor.h` (da pasta codigo do GuitarraAmp2.zip) para a pasta.
4. Abrir o Claude Code nessa pasta, com o Redmi ligado no USB, e mandar o pedido abaixo.
5. Fazer uma etapa por vez e testar no celular antes de pedir a próxima.

Primeiro pedido sugerido:

> Leia o PLANO.md e o motor.h. Crie o projeto Android descrito no plano (Kotlin + Compose + C++ com Oboe, CMake) e faça só a Etapa 1. Use o motor.h sem modificar a lógica de som. Compile com ./gradlew assembleDebug, instale no celular com adb e me diga o que testar. Se algo do plano não funcionar, explique antes de mudar a abordagem.

Dica: peça também um CLAUDE.md com os comandos de compilar, instalar e ler o logcat, para o Claude Code lembrar deles nas próximas sessões.
